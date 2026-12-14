/*
 * Whole-file reads and writes with the host's C library (host_files_bottom.c).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C"
{
#endif

/** @brief Read up to @p size bytes of @p path; the number read, or -1 on failure. */
long jkp_host_read_file( const char *path, void *buffer, unsigned long size );

/** @brief Replace @p path with @p size bytes; 0, or -1 on failure. */
int jkp_host_write_file( const char *path, const void *data, unsigned long size );

/** @brief Whether the environment variable @p name is set. */
int jkp_host_env_set( const char *name );

#ifdef __cplusplus
}
#endif
