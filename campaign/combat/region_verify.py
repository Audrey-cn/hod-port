"""Host-side differential checks for the native DLL_Region action and arm scheduler."""
from fc_verify import compare,module,Path,sys
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    m=module(Path(sys.argv[1])/'LegionstagepackEN/dll','enemy/DLL_Region',
        '74cf082123eb47dac18de664290f6785d2f0a1244767ebdcc566fac741d8917e',
        ' '.join('__'+s+x for s in ('save','rest') for x in
                 ('gprlr_24','gprlr_26','gprlr_27','gprlr_28','gprlr_29','fpr_28'))+
        ' sub_8BF12F98 sub_8BF19B60 sub_8BF19C40 sub_8BF19D20 sub_8BF13908 sub_8BF142F8 '
        'sub_8BF13118 sub_8BF10000 sub_8BF146F0 sub_8BF147F8 sub_8BF139D0 sub_8BF13BC8 '
        'sub_8BF13DC0 sub_8BF13F90 sub_8BF14968 sub_8BF140F0 sub_8BF122C0',
        [(1472,4),(7388,92),(196960,78),(0x30500,64),(201168,14)])
    compare('region_verify.cpp.in',[m])
