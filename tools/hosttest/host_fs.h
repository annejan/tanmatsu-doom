// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Included before every file of the PC test build: the SD card. Paths under
// /sd go to the folder of the run; rename() refuses a target that exists, as
// FATFS does; the card can be full, and the power can go at any write
// (host.c, "The SD card").
#pragma once

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

FILE* host_fopen(const char* path, const char* mode);
DIR*  host_opendir(const char* path);
int   host_open(const char* path, int flags, ...);
int   host_write(int fd, const void* data, size_t n);
int   host_mkdir(const char* path, mode_t mode);
int   host_rmdir(const char* path);
int   host_stat(const char* path, struct stat* st);
int   host_rename(const char* from, const char* to);
int   host_remove(const char* path);

#ifndef HOST_FS_ITSELF
#define fopen(p, m)   host_fopen(p, m)
#define opendir(p)    host_opendir(p)
#define open(...)     host_open(__VA_ARGS__)
#define write(f, d, n) host_write(f, d, n)
#define mkdir(p, m)   host_mkdir(p, m)
#define rmdir(p)      host_rmdir(p)
#define stat(p, s)    host_stat(p, s)
#define rename(a, b)  host_rename(a, b)
#define remove(p)     host_remove(p)
#define unlink(p)     host_remove(p)
#endif
