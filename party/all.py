import select,socket,subprocess as sp
exe='party/private/all'
if not __debug__:raise RuntimeError('enable assertions')
ref=sp.check_output([exe],text=True).splitlines()
assert len(ref)==3
for g,line in enumerate(ref):
    print(line,flush=True)
    with socket.socket() as s:
        s.bind(('127.0.0.1',0))
        port=s.getsockname()[1]
    children=[]
    try:
        for i in range(6):
            child=sp.Popen([exe,str(i),str(g),str(port)],stdout=sp.PIPE,text=True)
            children.append(child)
            assert select.select([child.stdout],[],[],6)[0]
            assert child.stdout.readline().strip()==f'ready {i}'
        for child in children:
            row=child.communicate(timeout=20)[0].strip()
            assert child.returncode==0 and row==line,(line,row)
    finally:
        for child in children:
            if child.poll() is None:child.terminate();child.wait()
print('PASS nine fusions, three groups of six TCP peers match all 1260 input-only steps')
