// SPDX-License-Identifier: MIT
// Copyright 2021 The Fuchsia Authors

.text

// memset implementation relying on Enhanced REP STOSB (ERMS).
// %rax = memset_stosb(%rdi, %rsi, %rdx)
.global memset_stosb
.type memset_stosb, @function
memset_stosb:
	// Save return value.
	mov %rdi, %r11

	mov %sil, %al
	mov %rdx, %rcx
	rep stosb

	mov %r11, %rax
	ret
.size memset_stosb, .-memset_stosb
