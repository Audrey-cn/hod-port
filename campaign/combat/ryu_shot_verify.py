"""Host-only comparison of dllshotFumaRyukotsuShot type lifecycle slots."""
from fc_verify import module,compare,Path,sys
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    m=module(Path(sys.argv[1])/'GetuFumastagepackEN/dll','shot/dllshotFumaRyukotsuShot',
        '1ac654d66471677cef4ad18898905205ad5a6ab03c5e7a8e1b4f2d2b3c0bd03f',
        'sub_854122A0 sub_854122B0 sub_85412230 sub_85412310',[])
    compare('ryu_shot_verify.cpp.in',[m])
