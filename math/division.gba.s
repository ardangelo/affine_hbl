.section .iwram, "ax", %progbits
.align 2
.arm

.global divideSpan16
.type divideSpan16, %function
divideSpan16:
#ifdef DIVISION_TRACE
	ldr     r2, =divisionTrace
	ldr     r3, [r2, #8]
	add     r3, r3, #1
	str     r3, [r2, #8]
#endif
	cmp     r1, #1
	bxeq    lr
	adr     r2, span_reciprocals - 8
	ldr     r2, [r2, r1, lsl #2]
	umull   r3, r2, r0, r2
	mul     r3, r2, r1
	cmp     r3, r0
	subhi   r2, r2, #1
	mov     r0, r2
	bx      lr
.size divideSpan16, .-divideSpan16

.align 2
span_reciprocals:
	.word 0x80000000, 0x55555556, 0x40000000, 0x33333334
	.word 0x2aaaaaab, 0x24924925, 0x20000000, 0x1c71c71d
	.word 0x1999999a, 0x1745d175, 0x15555556, 0x13b13b14
	.word 0x12492493, 0x11111112, 0x10000000


.align 2
.global compareScaled64
.type compareScaled64, %function
compareScaled64:
	push    {r4-r8, lr}
	mov     r8, r1, asr #31
	mov     r7, r2, asr #31
	cmp     r8, r7
	bne     .Lscaled_signs_differ
	mov     r4, r0
	mov     r5, r1
	cmp     r8, #0
	bge     .Lscaled_value_magnitude
	rsbs    r4, r0, #0
	rsc     r5, r1, #0
.Lscaled_value_magnitude:
	mov     r6, r2
	cmp     r7, #0
	rsbne   r6, r2, #0
	ldr     r2, [sp, #24]
	ldr     r7, [sp, #28]
	umull   r0, r1, r6, r2
	umull   r2, r3, r6, r7
	adds    r1, r1, r2
	adc     r3, r3, #0
	cmp     r3, #0
	bne     .Lscaled_magnitude_less
	cmp     r5, r1
	blo     .Lscaled_magnitude_less
	bhi     .Lscaled_magnitude_greater
	cmp     r4, r0
	blo     .Lscaled_magnitude_less
	bhi     .Lscaled_magnitude_greater
	mov     r0, #0
	pop     {r4-r8, lr}
	bx      lr
.Lscaled_magnitude_less:
	cmp     r8, #0
	movne   r0, #1
	moveq   r0, #-1
	pop     {r4-r8, lr}
	bx      lr
.Lscaled_magnitude_greater:
	cmp     r8, #0
	movne   r0, #-1
	moveq   r0, #1
	pop     {r4-r8, lr}
	bx      lr
.Lscaled_signs_differ:
	cmp     r8, #0
	movne   r0, #-1
	moveq   r0, #1
	pop     {r4-r8, lr}
	bx      lr
.size compareScaled64, .-compareScaled64

.align 2
.global fixedRatioQ16
.type fixedRatioQ16, %function
fixedRatioQ16:
	push    {r4-r11, lr}
.Lratio_saved_entry:
#ifdef DIVISION_TRACE
	ldr     r2, =divisionTrace
	ldr     r3, [r2]
	add     r3, r3, #1
	str     r3, [r2]
#endif
	cmp     r0, #0
	beq     .Lratio_zero
	cmp     r1, #0
	beq     .Lratio_divide_zero

	eor     r6, r0, r1
	mov     r6, r6, asr #31
	mov     r2, r0, asr #31
	eor     r4, r0, r2
	sub     r4, r4, r2
	mov     r2, r1, asr #31
	eor     r5, r1, r2
	sub     r5, r5, r2
.Lratio_magnitudes_ready:

	cmp     r5, #0x10000
	bhs     .Lratio_normalize
	cmp     r4, r5, lsl #16
	bhs     .Lratio_saturate

.Lratio_normalize:
	mov     r8, r5
	mov     r7, #0
	cmp     r8, #0x10000
	movlo   r8, r8, lsl #16
	addlo   r7, r7, #16
	cmp     r8, #0x1000000
	movlo   r8, r8, lsl #8
	addlo   r7, r7, #8
	cmp     r8, #0x10000000
	movlo   r8, r8, lsl #4
	addlo   r7, r7, #4
	cmp     r8, #0x40000000
	movlo   r8, r8, lsl #2
	addlo   r7, r7, #2
	cmp     r8, #0x80000000
	movlo   r8, r8, lsl #1
	addlo   r7, r7, #1

	adr     r3, ratio_seeds
	mov     r2, r8, lsr #27
	sub     r2, r2, #16
	ldr     r3, [r3, r2, lsl #2]
	mov     r2, r8, lsl #5
	mov     r2, r2, lsr #24
	sub     r2, r2, #128
	mov     r9, r3, lsl #16
	mov     r9, r9, lsr #16
	mov     r3, r3, asr #16
	mul     r3, r2, r3
	mov     r2, r3, asr #31
	eor     r3, r3, r2
	sub     r3, r3, r2
	add     r3, r3, #128
	mov     r3, r3, lsr #8
	eor     r3, r3, r2
	sub     r3, r3, r2
	add     r9, r9, r3
	mov     r9, r9, lsl #15

	umull   r2, r3, r8, r9
	mov     r3, r3, lsl #1
	orr     r3, r3, r2, lsr #31
	rsb     r3, r3, #0x80000000
	smull   r2, r3, r9, r3
	mov     r3, r3, lsl #1
	orr     r3, r3, r2, lsr #31
	add     r9, r9, r3

	umull   r2, r3, r4, r9
	rsb     r12, r7, #46
	cmp     r12, #32
	subhs   r12, r12, #32
	movhs   r9, r3, lsr r12
	bhs     .Lratio_estimated
	mov     r9, r2, lsr r12
	rsb     r12, r12, #32
	orr     r9, r9, r3, lsl r12

.Lratio_estimated:
	mov     r2, r4, lsl #16
	mov     r3, r4, lsr #16
	umull   r10, r11, r9, r5

	@ First exact correction.
	cmp     r11, r3
	bhi     .Lratio_decrement1
	blo     .Lratio_under1
	cmp     r10, r2
	bhi     .Lratio_decrement1
.Lratio_under1:
	subs    r12, r2, r10
	sbc     lr, r3, r11
	cmp     lr, #0
	bne     .Lratio_increment1
	cmp     r12, r5
	bhs     .Lratio_increment1
	b       .Lratio_apply_sign
.Lratio_decrement1:
	sub     r9, r9, #1
	subs    r10, r10, r5
	sbc     r11, r11, #0
	b       .Lratio_correction2
.Lratio_increment1:
	add     r9, r9, #1
	adds    r10, r10, r5
	adc     r11, r11, #0

.Lratio_correction2:
	cmp     r11, r3
	bhi     .Lratio_decrement2
	blo     .Lratio_under2
	cmp     r10, r2
	bhi     .Lratio_decrement2
.Lratio_under2:
	subs    r12, r2, r10
	sbc     lr, r3, r11
	cmp     lr, #0
	bne     .Lratio_increment2
	cmp     r12, r5
	bhs     .Lratio_increment2
	b       .Lratio_apply_sign
.Lratio_decrement2:
	sub     r9, r9, #1
	subs    r10, r10, r5
	sbc     r11, r11, #0
	b       .Lratio_validate
.Lratio_increment2:
	add     r9, r9, #1
	adds    r10, r10, r5
	adc     r11, r11, #0

.Lratio_validate:
	cmp     r11, r3
	bhi     .Lratio_fallback
	blo     .Lratio_validate_under
	cmp     r10, r2
	bhi     .Lratio_fallback
.Lratio_validate_under:
	subs    r12, r2, r10
	sbc     lr, r3, r11
	cmp     lr, #0
	bne     .Lratio_fallback
	cmp     r12, r5
	blo     .Lratio_apply_sign

.Lratio_fallback:
#ifdef DIVISION_TRACE
	ldr     r12, =divisionTrace
	ldr     lr, [r12, #20]
	add     lr, lr, #1
	str     lr, [r12, #20]
#endif
	mov     r2, r4, lsl #16
	mov     r3, r4, lsr #16
	mov     r9, #0
	mov     r12, #31
.Lratio_restore_loop:
	mov     r10, r5, lsl r12
	rsb     lr, r12, #32
	mov     r11, r5, lsr lr
	cmp     r3, r11
	blo     .Lratio_restore_next
	bhi     .Lratio_restore_take
	cmp     r2, r10
	blo     .Lratio_restore_next
.Lratio_restore_take:
	subs    r2, r2, r10
	sbc     r3, r3, r11
	mov     lr, #1
	orr     r9, r9, lr, lsl r12
.Lratio_restore_next:
	subs    r12, r12, #1
	bpl     .Lratio_restore_loop

.Lratio_apply_sign:
	cmp     r6, #0
	bne     .Lratio_negative
	cmp     r9, #0x80000000
	bhs     .Lratio_positive_saturate
	mov     r0, r9
	pop     {r4-r11, lr}
	bx      lr
.Lratio_negative:
	cmp     r9, #0x80000000
	bhs     .Lratio_negative_saturate
	rsb     r0, r9, #0
	pop     {r4-r11, lr}
	bx      lr

.Lratio_zero:
	mov     r0, #0
	pop     {r4-r11, lr}
	bx      lr
.Lratio_divide_zero:
	cmp     r0, #0
	movlt   r0, #0x80000000
	mvnge   r0, #0x80000000
	pop     {r4-r11, lr}
	bx      lr
.Lratio_saturate:
	cmp     r6, #0
	bne     .Lratio_negative_saturate
.Lratio_positive_saturate:
	mvn     r0, #0x80000000
	pop     {r4-r11, lr}
	bx      lr
.Lratio_negative_saturate:
	mov     r0, #0x80000000
	pop     {r4-r11, lr}
	bx      lr
.size fixedRatioQ16, .-fixedRatioQ16

.align 2
ratio_seeds:
	.word 0xf0f2f859, 0xf29dea25, 0xf405dd7a, 0xf538d21d
	.word 0xf641c7db, 0xf722be8e, 0xf7e7b615, 0xf896ae54
	.word 0xf92ca736, 0xf9b4a0a6, 0xfa2b9a96, 0xfa9694f6
	.word 0xfaf68fbc, 0xfb4b8adc, 0xfb99864e, 0xfbdf820a

.align 2
.global normalizedRatioQ16
.type normalizedRatioQ16, %function
normalizedRatioQ16:
#ifdef DIVISION_TRACE
	push    {r4, lr}
	ldr     r12, =divisionTrace
	ldr     r4, [r12, #4]
	add     r4, r4, #1
	str     r4, [r12, #4]
	pop     {r4, lr}
#endif
	orrs    r12, r2, r3
	bne     .Lnormalized_finite
	orrs    r12, r0, r1
	moveq   r0, #0
	bxeq    lr
	cmp     r1, #0
	movlt   r0, #0x80000000
	mvnge   r0, #0x80000000
	bx      lr

.Lnormalized_finite:
	push    {r4-r11, lr}
	mov     lr, r1, asr #31
	mov     r8, r3, asr #31
	eor     r4, r0, lr
	eor     r5, r1, lr
	subs    r4, r4, lr
	sbc     r5, r5, lr
	eor     r6, r2, r8
	eor     r7, r3, r8
	subs    r6, r6, r8
	sbc     r7, r7, r8

	cmp     r5, r7
	movhi   r0, r4
	movhi   r1, r5
	bhi     .Lnormalized_bit_length
	movlo   r0, r6
	movlo   r1, r7
	blo     .Lnormalized_bit_length
	cmp     r4, r6
	movhi   r0, r4
	movhi   r1, r5
	movls   r0, r6
	movls   r1, r7

.Lnormalized_bit_length:
	cmp     r1, #0
	moveq   r2, #0
	movne   r0, r1
	movne   r2, #32
	cmp     r0, #0x10000
	movhs   r0, r0, lsr #16
	addhs   r2, r2, #16
	cmp     r0, #0x100
	movhs   r0, r0, lsr #8
	addhs   r2, r2, #8
	cmp     r0, #0x10
	movhs   r0, r0, lsr #4
	addhs   r2, r2, #4
	cmp     r0, #4
	movhs   r0, r0, lsr #2
	addhs   r2, r2, #2
	cmp     r0, #2
	addhs   r2, r2, #1
	add     r2, r2, #1
	cmp     r2, #30
	ble     .Lnormalized_restore_signs
	sub     r2, r2, #30
	cmp     r2, #32
	bhs     .Lnormalized_shift_high
	rsb     r3, r2, #32
	mov     r4, r4, lsr r2
	orr     r4, r4, r5, lsl r3
	mov     r6, r6, lsr r2
	orr     r6, r6, r7, lsl r3
	b       .Lnormalized_restore_signs

.Lnormalized_shift_high:
	sub     r2, r2, #32
	mov     r4, r5, lsr r2
	mov     r6, r7, lsr r2
.Lnormalized_restore_signs:
	cmp     r4, #0
	beq     .Lratio_zero
	cmp     r6, #0
	beq     .Lnormalized_divide_zero
	mov     r5, r6
	eor     r6, lr, r8
	b       .Lratio_magnitudes_ready
.Lnormalized_divide_zero:
	cmp     lr, #0
	movne   r0, #0x80000000
	mvneq   r0, #0x80000000
	pop     {r4-r11, lr}
	bx      lr
.size normalizedRatioQ16, .-normalizedRatioQ16

