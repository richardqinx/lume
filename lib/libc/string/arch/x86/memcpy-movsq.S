// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors

.text

// memcpy implementation that copies 8 bytes at a time when possible.
// %rax = memcpy_movsq(%rdi, %rsi, %rdx)
.global memcpy_movsq
.type memcpy_movsq, @function
memcpy_movsq:
	// Save return value.
	mov %rdi, %rax

	// Copy all of the 8-byte chunks we can.
	mov %rdx, %rcx
	shr $3, %rcx
	rep movsq

	// Copy the remaining 0..7 bytes.
	mov %rdx, %rcx
	and $0x7, %rcx
	rep movsb
	ret
.size memcpy_movsq, .-memcpy_movsq
