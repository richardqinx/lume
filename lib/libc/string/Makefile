# SPDX-License-Identifier: GPL-3.0-or-later
#
# Makefile for Lume kernel memory and string routines.
#

# Prevent the compiler from turning loops inside memcpy/memmove/memset into
# recursive calls to themselves under -O2.
ccflags-y += -fno-builtin -fno-tree-loop-distribute-patterns

obj-y += memcpy.o
obj-y += memmove.o
obj-y += memset.o
obj-y += memcmp.o
obj-y += memchr.o
obj-y += strlen.o
obj-y += strnlen.o
obj-y += strcmp.o
obj-y += strncmp.o
obj-y += strchr.o
obj-y += strrchr.o
obj-y += strpbrk.o
obj-y += strspn.o
obj-y += strcspn.o
obj-y += strcpy.o
obj-y += strncpy.o
obj-y += strcat.o
obj-y += strncat.o
obj-y += strlcpy.o
obj-y += strlcat.o
obj-y += strtok.o
obj-y += strcoll.o
obj-y += strxfrm.o
obj-y += strnicmp.o
obj-y += strstr.o

obj-$(CONFIG_X86_64) += arch/x86/
