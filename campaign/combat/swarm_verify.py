"""Host-only executable checks for DLL_PsBeel."""
from fc_verify import compare,module,Path,sys
if __name__=='__main__':
    if not __debug__:raise RuntimeError('enable assertions')
    m=module(Path(sys.argv[1])/'BeelzebubstagepackEN/dll','enemy/DLL_PsBeel',
        'c1c27904df1fe3ad369a5d9674996fc74e266680407faf4fff2655218760ccbd',
        '__savegprlr_28 __restgprlr_28 __savegprlr_29 __restgprlr_29 '
        '__savegprlr_18 __savefpr_18 __savegprlr_24 __restgprlr_24 sub_8BF134D8 sub_8BF14218 sub_8BF13BE0 '
        'sub_8BF13200 sub_8BF142B0 sub_8BF12B70 sub_8BF12DE0',
        [(7444,211),(0x31500,127)])
    # Run only the threshold prologue of 3BE0. The following instruction
    # starts the display, damage-component and fragment effects loop.
    prefix,rest=m[0].split('DEFINE_REX_FUNC(sub_8BF13BE0)')
    prologue=rest[:rest.index('// lfs f23,192(r11)')]
    rest=rest[rest.index('\n}')+2:]
    m=(prefix+'DEFINE_REX_FUNC(sub_8BF13BE0)'+prologue+' put(entity+17652,ctx.r21.u32);\n}'+rest,m[1])
    compare('swarm_verify.cpp.in',[m])
    m=module(Path(sys.argv[1])/'BeelzebubstagepackEN/dll','shot/dllshotPsBeelShot',
        '8262f574d028db020cc046966672cb99cbd25af598b42e789db6742230197ca8',
        'sub_85492890',[(7408,127)])
    compare('flight_verify.cpp.in',[m])
