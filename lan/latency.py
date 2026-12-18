"""Delay both directions with independent timers, preserving TCP order. Loopback only."""
import asyncio as aio,sys,socket
LOCAL='127.0.0.1'
async def trial(name,ms,pause=0,upload=0):
    with socket.socket() as s:
        s.bind((LOCAL,0))
        port=s.getsockname()[1]
    async def relay(r,w):
        rr,ww=await aio.open_connection(LOCAL,port)
        async def pipe(src,dst):
            loop=aio.get_running_loop()
            try:
                while data:=await src.read(16384):
                    loop.call_later(ms*.001,dst.write,data)
            except ConnectionError: pass
            finally:loop.call_later(ms*.001,dst.close)
        await aio.gather(pipe(r,ww),pipe(rr,w))
    procs=[]
    async with await aio.start_server(relay,LOCAL,0) as bridge:
        via=bridge.sockets[0].getsockname()[1]
        try:
            for i in range(6):
                p=await aio.create_subprocess_exec('private/'+name,str(i),str(via if i else port),str(pause),str(upload),stdout=aio.subprocess.PIPE)
                procs.append(p)
                b=await aio.wait_for(procs[0].stdout.readline(),6)
                if b.strip()!=('joined %d'%(i+1)).encode():raise RuntimeError(b)
            rows=await aio.gather(*(p.communicate() for p in procs))
            out=[s.decode().strip().splitlines()[-1] for s,_ in rows]
            print(f'{name} one_way_ms={ms} one_guest_pause_ms={pause} upload_ms={upload}',*out,sep='\n',flush=True)
            assert all(p.returncode==0 for p in procs)
            parsed=[dict(x.split('=') for x in row.split()) for row in out]
            assert {int(d['slot']) for d in parsed}==set(range(6))
            assert all(d['tick']=='241' and d['digest']==parsed[0]['digest'] for d in parsed)
            return parsed[0]['digest'],float(parsed[0]['speed'])
        finally:
            for p in procs:
                if p.returncode is None:p.kill()
            await aio.gather(*(p.wait() for p in procs))
async def main():
    proof=set()
    for ms in (0,11):
        a,b=[await trial(n,ms) for n in ('serial','pipeline')]
        proof.update((a[0],b[0]))
        print('delay_ms=%d serial=%.5f pipeline=%.5f'%(ms,a[1],b[1]),flush=True)
    h,speed=await trial('pipeline',6,360)
    proof.add(h)
    print('360ms guest suspension, whole-run host speed',speed)
    h,speed=await trial('pipeline',0,0,1050)
    proof.add(h)
    print('1050ms deferred readiness, whole-run host speed',speed)
    assert len(proof)==1
    print('6 seats x 6 trials identical final digest',proof.pop())
aio.run(main())
