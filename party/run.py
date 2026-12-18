"""Same 3350 game ticks run once in memory and then across six TCP peers."""
import select,socket,subprocess as sp
exe='party/private/check'
with socket.socket() as s:
    s.bind(('127.0.0.1',0))
    port=s.getsockname()[1]
if not __debug__:raise RuntimeError('assertions required')
expected=sp.check_output([exe],text=True)
print(expected,end='',flush=True)
children=[]
try:
    for i in range(6):
        child=sp.Popen([exe,str(i),str(port)],stdout=sp.PIPE,text=True)
        children.append(child)
        assert select.select([child.stdout],[],[],6)[0]
        assert child.stdout.readline().strip()==f'ready {i}'
    for child in children:
        row=child.communicate(timeout=55)[0].strip()
        assert child.returncode==0 and row==expected.splitlines()[0],row
    print('PASS 6 TCP peers, identical to the input-only reference')
finally:
    for child in children:
        if child.poll() is None:child.terminate();child.wait()
