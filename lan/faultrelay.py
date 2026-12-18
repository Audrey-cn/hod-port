"""Loopback TCP frame relay for independent-process fault injection.

Frames are the production LN v1 packets. The relay reads complete frames so
faults can target protocol kinds and Keys frame indexes, then writes bytes
with delays or partial-chunk splits. TCP order is preserved per direction.
"""
import asyncio as aio
import socket

LOCAL = '127.0.0.1'


async def free_port():
    with socket.socket() as s:
        s.bind((LOCAL, 0))
        return s.getsockname()[1]


class Frame:
    __slots__ = ('kind', 'body', 'raw')

    def __init__(self, kind, body, raw):
        self.kind = kind
        self.body = body
        self.raw = raw

    @property
    def index(self):
        if self.kind == 5 and len(self.body) >= 8:
            return int.from_bytes(self.body[4:8], 'big')
        return 0


async def read_frame(reader):
    header = await reader.readexactly(8)
    size = int.from_bytes(header[4:8], 'big')
    if size > 1 << 20:
        raise ValueError('oversize relay frame')
    body = await reader.readexactly(size) if size else b''
    return Frame(header[3], body, header + body)


class Bridge:
    """Accepts guests in launch order and forwards each to upstream host."""

    def __init__(self, upstream_port, fault):
        self.upstream_port = upstream_port
        self.fault = fault          # fault(direction, seat, frame) -> action or None
        self.connections = 0
        self.server = None
        self.tasks = []

    async def start(self):
        self.server = await aio.start_server(self._accept, LOCAL, 0)
        return self.server.sockets[0].getsockname()[1]

    async def stop(self):
        if self.server:
            self.server.close()
            await self.server.wait_closed()
        for t in self.tasks:
            if not t.done():
                t.cancel()
        await aio.gather(*self.tasks, return_exceptions=True)

    async def _accept(self, gr, gw):
        seat = self.connections + 1
        self.connections += 1
        try:
            ur, uw = await aio.open_connection(LOCAL, self.upstream_port)
        except OSError:
            gw.close()
            return
        writers = (gw, uw)

        def close():
            for w in writers:
                try:
                    w.transport.abort()
                except Exception:
                    try:
                        w.close()
                    except Exception:
                        pass

        async def pipe(reader, writer, direction):
            # Ordered sender preserves per-direction frame order while allowing
            # a scheduled frame delay without serializing arrival scheduling.
            queue = aio.Queue()

            async def sender():
                while True:
                    item = await queue.get()
                    if item is None:
                        break
                    release, chunks = item
                    wait = release - aio.get_running_loop().time()
                    if wait > 0:
                        await aio.sleep(wait)
                    for chunk, gap_ms in chunks:
                        writer.write(chunk)
                        await writer.drain()
                        if gap_ms:
                            await aio.sleep(gap_ms / 1000.0)

            sending = aio.create_task(sender())
            try:
                while True:
                    frame = await read_frame(reader)
                    action = self.fault(direction, seat, frame) or {}
                    release = aio.get_running_loop().time() + action.get('delay_ms', 0) / 1000.0
                    chunks = action.get('chunks')
                    if chunks is None:
                        chunks = [] if action.get('drop') else [(frame.raw, 0)]
                    await queue.put((release, chunks))
                    if action.get('close_after'):
                        # Flush this frame before tearing the connection down.
                        await queue.put(None)
                        await sending
                        close()
                        return
                    if action.get('close_now'):
                        close()
                        return
            except (aio.IncompleteReadError, ConnectionError, OSError, ValueError):
                pass
            finally:
                await queue.put(None)
                try:
                    await sending
                except Exception:
                    pass
                close()

        self.tasks.append(aio.create_task(pipe(gr, uw, ('c2s', seat))))
        self.tasks.append(aio.create_task(pipe(ur, gw, ('s2c', seat))))
