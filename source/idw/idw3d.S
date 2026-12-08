/*
 * idw3d.S - 3-D Inverse Distance Weighting voxel generator (Cortex-M4F, GNU as)
 *
 * C prototype (see idw.h):
 *   void idw3d_asm(const idw_node_t *nodes, uint32_t n, const idw_grid_t *g,
 *                  float *out, idw_stats_t *st);
 *
 * For every voxel p (z outer, y middle, x inner loop - same order as idw.h):
 *     d2_i = |p - node_i|^2                (no sqrt: power p = 2)
 *     if d2_i < EPS : value = v_i          (voxel lies on a node)
 *     else          : value = sum(v_i / d2_i) / sum(1 / d2_i)
 * and keeps running min, max, argmax and sum (for the mean) of the field.
 *
 * Calling convention (AAPCS): r0-r3 = first four args, 5th arg on the stack.
 * r4-r11 and s16-s31 are callee-saved, so the ones used here are pushed.
 * Requirements: n >= 1, nx, ny, nz >= 1 (checked by the caller).
 *
 * Register allocation
 *   r0  nodes base             s0-s3  current node x, y, z, v (scratch)
 *   r1  n (node count)         s4     d2
 *   r2  grid pointer           s5     w = 1/d2
 *   r3  out pointer (advances) s6     voxel value
 *   r4  k counter (z)          s16    voxel z     s17 voxel y   s18 voxel x
 *   r5  j counter (y)          s19    EPS         s20 num       s21 den
 *   r6  i counter (x)          s22    1.0         s23 min       s24 max
 *   r7  node pointer           s25    0.0         s26/27/28 step x/y/z
 *   r8  node counter           s29    sum of all voxel values
 *   r9  argmax index           r10    current voxel index
 *   r11 stats pointer          r12    scratch for constants
 *
 * Grid offsets: nx 0, ny 2, nz 4, origin 8/12/16, step 20/24/28.
 * Stats offsets: min 0, max 4, argmax 8, mean 12.
 *
 * AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
 */
    .syntax unified
    .cpu    cortex-m4
    .fpu    fpv4-sp-d16
    .thumb

    .text
    .align  2
    .global idw3d_asm
    .type   idw3d_asm, %function
idw3d_asm:
    push    {r4-r11, lr}            @ save callee-saved core regs (9 words = 36 bytes)
    ldr     r11, [sp, #36]          @ 5th argument (st) sits just above the saved regs
    cmp     r1, #0                  @ no nodes -> nothing to interpolate
    beq     .Lret
    vpush   {s16-s29}               @ save callee-saved FP regs we use

    @ ---- constants and accumulators -------------------------------------
    ldr     r12, =0x358637BD        @ 1.0e-6f bit pattern (EPS)
    vmov    s19, r12
    vmov.f32 s22, #1.0              @ 1.0 (fits the VMOV immediate encoding)
    movs    r12, #0
    vmov    s25, r12                @ 0.0 (0.0 has no VMOV immediate form)
    vmov.f32 s29, s25               @ sum = 0
    ldr     r12, =0x7F7FFFFF        @ +FLT_MAX
    vmov    s23, r12                @ min starts at +FLT_MAX
    ldr     r12, =0xFF7FFFFF        @ -FLT_MAX
    vmov    s24, r12                @ max starts at -FLT_MAX
    movs    r9, #0                  @ argmax = 0
    movs    r10, #0                 @ voxel index = 0
    vldr    s26, [r2, #20]          @ step x
    vldr    s27, [r2, #24]          @ step y
    vldr    s28, [r2, #28]          @ step z

    @ ---- z loop -----------------------------------------------------------
    ldrh    r4, [r2, #4]            @ k = nz
    vldr    s16, [r2, #16]          @ z = origin z
.Lloop_k:
    @ ---- y loop -----------------------------------------------------------
    ldrh    r5, [r2, #2]            @ j = ny
    vldr    s17, [r2, #12]          @ y = origin y
.Lloop_j:
    @ ---- x loop -----------------------------------------------------------
    ldrh    r6, [r2, #0]            @ i = nx
    vldr    s18, [r2, #8]           @ x = origin x
.Lloop_i:
    vmov.f32 s20, s25               @ num = 0
    vmov.f32 s21, s25               @ den = 0
    mov     r7, r0                  @ node pointer = first node
    mov     r8, r1                  @ node counter = n

    @ ---- node loop: accumulate weights -----------------------------------
.Lloop_n:
    vldmia  r7!, {s0-s3}            @ load x, y, z, v of one node, r7 += 16
    vsub.f32 s0, s0, s18            @ dx = node.x - x
    vsub.f32 s1, s1, s17            @ dy = node.y - y
    vsub.f32 s2, s2, s16            @ dz = node.z - z
    vmul.f32 s4, s0, s0             @ d2  = dx*dx
    vfma.f32 s4, s1, s1             @ d2 += dy*dy   (fused multiply-add)
    vfma.f32 s4, s2, s2             @ d2 += dz*dz
    vcmp.f32 s4, s19                @ compare d2 with EPS
    vmrs    APSR_nzcv, fpscr        @ copy FPU flags to the core flags
    bmi     .Lon_node               @ d2 < EPS: voxel sits on this node
    vdiv.f32 s5, s22, s4            @ w = 1 / d2
    vfma.f32 s20, s5, s3            @ num += w * v
    vadd.f32 s21, s21, s5           @ den += w
    subs    r8, r8, #1              @ next node
    bne     .Lloop_n
    vdiv.f32 s6, s20, s21           @ value = num / den
    b       .Lstore
.Lon_node:
    vmov.f32 s6, s3                 @ value = v of the coincident node

    @ ---- store voxel and update statistics --------------------------------
.Lstore:
    vstmia  r3!, {s6}               @ *out++ = value
    vadd.f32 s29, s29, s6           @ sum += value
    vcmp.f32 s6, s24                @ value > max ?
    vmrs    APSR_nzcv, fpscr
    ble     .Lnot_max
    vmov.f32 s24, s6                @ max = value
    mov     r9, r10                 @ argmax = current index
.Lnot_max:
    vcmp.f32 s6, s23                @ value < min ?
    vmrs    APSR_nzcv, fpscr
    bpl     .Lnot_min
    vmov.f32 s23, s6                @ min = value
.Lnot_min:
    adds    r10, r10, #1            @ index++

    @ ---- advance x, y, z ---------------------------------------------------
    vadd.f32 s18, s18, s26          @ x += step x
    subs    r6, r6, #1
    bne     .Lloop_i
    vadd.f32 s17, s17, s27          @ y += step y
    subs    r5, r5, #1
    bne     .Lloop_j
    vadd.f32 s16, s16, s28          @ z += step z
    subs    r4, r4, #1
    bne     .Lloop_k

    @ ---- write statistics ---------------------------------------------------
    vstr    s23, [r11, #0]          @ st->min
    vstr    s24, [r11, #4]          @ st->max
    str     r9,  [r11, #8]          @ st->argmax
    vmov    s0, r10                 @ voxel count (integer) ...
    vcvt.f32.u32 s0, s0             @ ... converted to float
    vdiv.f32 s0, s29, s0            @ mean = sum / count
    vstr    s0,  [r11, #12]         @ st->mean

    vpop    {s16-s29}               @ restore FP regs
.Lret:
    pop     {r4-r11, pc}            @ restore core regs and return

    .ltorg                          @ literal pool for the ldr r12, =const above
    .size   idw3d_asm, . - idw3d_asm


/*
 * uint32_t idw_gather_asm(const idw_gather_t *a, idw_node_t *dst);
 *
 * Builds the IDW input array from one sampling round: every node whose
 * status byte is 0 contributes (x, y, z, value) to dst; failed nodes are
 * skipped. Returns the number of nodes written (r0).
 *
 *   r0 a (then count)   r1 dst (advances)   r2 node pointer   r3 status pointer
 *   r4 value pointer    r5 value stride     r6 nodes left     r7 valid count
 *   s0-s3 x, y, z, v (scratch, caller-saved - no vpush needed)
 */
    .align  2
    .global idw_gather_asm
    .type   idw_gather_asm, %function
idw_gather_asm:
    push    {r4-r7, lr}
    ldr     r2, [r0, #0]            @ a->nodes
    ldr     r3, [r0, #4]            @ a->status
    ldr     r4, [r0, #8]            @ a->values
    ldr     r5, [r0, #12]           @ a->value_stride
    ldr     r6, [r0, #16]           @ a->n
    movs    r7, #0                  @ valid count = 0
    cbz     r6, .Lg_done            @ empty list
.Lg_loop:
    ldrsb   r12, [r3], #1           @ status of this node, status pointer++
    cmp     r12, #0                 @ 0 = valid reading
    bne     .Lg_skip
    vldr    s0, [r2, #4]            @ node x
    vldr    s1, [r2, #8]            @ node y
    vldr    s2, [r2, #12]           @ node z
    vldr    s3, [r4]                @ value of the selected channel
    vstmia  r1!, {s0-s3}            @ store idw_node_t, dst += 16
    adds    r7, r7, #1              @ count++
.Lg_skip:
    adds    r2, r2, #16             @ next node_t
    add     r4, r4, r5              @ next node's value
    subs    r6, r6, #1
    bne     .Lg_loop
.Lg_done:
    mov     r0, r7                  @ return count
    pop     {r4-r7, pc}
    .size   idw_gather_asm, . - idw_gather_asm
