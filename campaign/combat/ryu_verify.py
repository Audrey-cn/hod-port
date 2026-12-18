"""Host-only comparison of all three DLL_Ryukotsu action selectors."""
from fc_verify import module,compare,Path,sys
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    m=module(Path(sys.argv[1])/'GetuFumastagepackEN/dll','enemy/DLL_Ryukotsu',
        'a2df4d50a9e1f6d66c4082ac8e9c7ae2dd0b2c4fb79e943233ec28d344e6ec37',
        '__savegprlr_26 __restgprlr_26 __savegprlr_27 __restgprlr_27 '
        'sub_8BF13138 sub_8BF13A38 sub_8BF14140',
        [(7368,130),(201048,27)])
    compare('ryu_verify.cpp.in',[m])
