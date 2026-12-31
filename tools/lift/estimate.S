# About 1 / x and about 1 / root of x, to the last bit as the Wii's processor gives them (ps3/src/estimate.h, which has the tables and
# says whose they are). The number comes and goes at EST(r13); r2 is free, all others are put back. Carry is left alone, and so
# are all compare bits. tools/lift/estimate.sh makes estimate.inc of this.
	.machine "cell"
	.set EST, -0x3A80 + 0x6C0	# lift.h: ctx::EST
	.set RES, -0x3A80 + 0x700
	.set ROOT, -0x3A80 + 0x800
	.macro BEGIN
	std	3, EST+8(13)
	std	4, EST+16(13)
	std	5, EST+24(13)
	std	6, EST+32(13)
	mfocrf	6, 1
	ld	3, EST(13)
	.endm
	.macro END
	std	3, EST(13)
	mtocrf	1, 6
	ld	6, EST+32(13)
	ld	5, EST+24(13)
	ld	4, EST+16(13)
	ld	3, EST+8(13)
	.endm
# The Wii takes the second factor of a single product with 25 bits: a number that has more is rounded first
factor:
	std	3, EST+8(13)
	ld	3, EST(13)
	rlwinm	2, 3, 0, 4, 4
	rldicr	3, 3, 0, 36
	add	3, 3, 2
	std	3, EST(13)
	ld	3, EST+8(13)
factor_end:
res:
	BEGIN
	rldicl	4, 3, 12, 53
	addi	2, 4, -895
	cmplwi	7, 2, 254
	blt+	7, 5f
	cmplwi	7, 4, 895
	rldicl	5, 3, 0, 12
	bge	7, 1f
	or	5, 5, 4			# below what one float holds
	cmpldi	7, 5, 0
	rldicr	3, 3, 0, 0
	li	2, 0x7FF
	sldi	2, 2, 52
	beq	7, 2f
	lis	2, 0x47EF
	ori	2, 2, 0xFFFF
	sldi	2, 2, 32
	oris	2, 2, 0xE000
2:	or	3, 3, 2
	b	9f
1:	cmplwi	7, 4, 0x7FF
	bne	7, 3f
	cmpldi	7, 5, 0
	beq	7, 3f
	li	2, 1			# not a number stays that
	sldi	2, 2, 51
	or	3, 3, 2
	b	9f
3:	rldicr	3, 3, 0, 0
	b	9f
5:	rldicl	5, 3, 17, 59
	rldicl	2, 3, 27, 54
	slwi	5, 5, 3
	nor	4, 4, 4
	add	5, 5, 13
	addi	4, 4, 0x7FE
	rldicr	3, 3, 0, 0
	sldi	4, 4, 52
	or	3, 3, 4
	lwz	4, RES+4(5)
	lwz	5, RES(5)
	mullw	2, 2, 4
	addi	2, 2, 1
	srwi	2, 2, 1
	subf	2, 2, 5
	sldi	2, 2, 29
	or	3, 3, 2
9:	END
res_end:
root:
	BEGIN
	rldicl	4, 3, 12, 52
	addi	2, 4, -1
	cmplwi	7, 2, 0x7FE
	blt+	7, 5f
	rldicl	5, 3, 0, 12
	rldicl	2, 4, 0, 53
	cmplwi	7, 2, 0x7FF
	beq	7, 1f
	or	2, 2, 5
	cmpldi	7, 2, 0
	bne	7, 2f
	li	2, 0x7FF		# of nothing: without end
	sldi	2, 2, 52
	or	3, 3, 2
	b	9f
1:	cmpldi	7, 5, 0
	beq	7, 2f
	li	2, 1
	sldi	2, 2, 51
	or	3, 3, 2
	b	9f
2:	cmplwi	7, 4, 0x7FF
	blt	7, 3f
	li	3, 0
	beq	7, 9f
	li	3, 0x7FF8		# of what is below nothing: no number
	sldi	3, 3, 48
	b	9f
3:	cntlzd	2, 5			# a very small one is made whole first
	addi	2, 2, -11
	sld	5, 5, 2
	nor	4, 2, 2
	addi	4, 4, 2
	rldicl	5, 5, 0, 12
	sldi	3, 4, 52
	or	3, 3, 5
5:	rldicl	5, 3, 16, 59
	addi	4, 4, 0x403
	slwi	5, 5, 3
	rldicl	2, 3, 27, 53
	add	5, 5, 13
	srwi	4, 4, 1
	lwz	3, ROOT+4(5)
	nor	4, 4, 4
	lwz	5, ROOT(5)
	addi	4, 4, 0x800
	mullw	2, 2, 3
	sldi	3, 4, 52
	subf	2, 2, 5
	sldi	2, 2, 26
	or	3, 3, 2
9:	END
root_end:
