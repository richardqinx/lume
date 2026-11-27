// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors

.text

// %rax = memcpy_movsb(%rdi, %rsi, %rdx)
.global memcpy_movsb
.type memcpy_movsb, @function
memcpy_movsb:
	// Save return value.
	mov %rdi, %rax

	mov %rdx, %rcx
	rep movsb
	ret
.size memcpy_movsb, .-memcpy_movsb
