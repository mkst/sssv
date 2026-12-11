glabel func_80125900
    lui     $t0, %hi(_mainSegmentBssStart)
    addiu   $t0, $t0, %lo(_mainSegmentBssStart)
    lui     $t1, %hi(_mainSegmentBssEnd)
    addiu   $t1, $t1, %lo(_mainSegmentBssEnd)
.Lclear_bss:
    sw      $zero, 0($t0)
    addiu   $t0, $t0, 4
    bne     $t0, $t1, .Lclear_bss
     nop
    lui     $sp, %hi(D_8015E1D0 + 0x2200)
    addiu   $sp, $sp, %lo(D_8015E1D0 + 0x2200)
    j       func_80125950
     nop
endlabel func_80125900
