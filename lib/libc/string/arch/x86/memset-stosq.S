// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors

.text

// memset implementation that sets 8 bytes at a time when possible.
// %rax = memset_stosq(%rdi, %rsi, %rdx)
.global memset_stosq
.type memset_stosq, @function
memset_stosq:
	// Save return value.
	mov %rdi, %r11

	// Create an 8-byte copy of the byte pattern.
	mov %rdx, %rcx
	movzx %sil, %rax
	movq $0x0101010101010101, %r10
	mul %r10
	mov %rcx, %rdx

	// Set all of the 8-byte chunks we can.
	shr $3, %rcx
	rep stosq

	// Set the remaining 0..7 bytes.
	mov %rdx, %rcx
	and $0x7, %rcx
	rep stosb

	mov %r11, %rax
	ret
.size memset_stosq, .-memset_stosq
