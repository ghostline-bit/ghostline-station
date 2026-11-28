/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * GLS_SMALL: optimise a function for size (as -Oz does for the vendor UI
 * files), so the Ghostline layer fits the FM-1 flash layout. sdk/Build.ps1
 * compiles app/ghostline with -O2 and must not be changed; clang's minsize
 * attribute gives the same result per function and survives LTO. */
#ifndef GLS_ATTR_H
#define GLS_ATTR_H
#if defined(__clang__)
#define GLS_SMALL __attribute__((minsize))
#else
#define GLS_SMALL
#endif
#endif
