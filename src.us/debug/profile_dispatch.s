    .set noreorder
    .text
    .globl profile_dispatch
    .type profile_dispatch, @function
profile_dispatch:
    # Runs with interrupts disabled before __osPopThread. Use scratch
    # registers only, preserving the queue argument and return address.
    mfc0    $t0, $9
    lui     $t1, %hi(gProfileDispatchCount)
    lw      $t2, %lo(gProfileDispatchCount)($t1)
    sw      $t0, %lo(gProfileDispatchCount)($t1)
    beqz    $t2, .Lnext
     subu   $t0, $t0, $t2
    lui     $t1, %hi(gProfileThreadIndex)
    lw      $t2, %lo(gProfileThreadIndex)($t1)
    lui     $t1, %hi(gProfileThreadCycles)
    addiu   $t1, $t1, %lo(gProfileThreadCycles)
    sll     $t2, $t2, 2
    addu    $t1, $t1, $t2
    lw      $t2, 0($t1)
    addu    $t2, $t2, $t0
    sw      $t2, 0($t1)
.Lnext:
    lw      $t1, 0($a0)
    lw      $t2, 20($t1)  # OSThread.id, o32
    sltiu   $t1, $t2, 16
    bnez    $t1, .Lsave
     nop
    li      $t2, 16       # Other thread IDs
.Lsave:
    lui     $t1, %hi(gProfileThreadIndex)
    sw      $t2, %lo(gProfileThreadIndex)($t1)
    j       __osPopThread
     nop
    .size profile_dispatch, . - profile_dispatch
