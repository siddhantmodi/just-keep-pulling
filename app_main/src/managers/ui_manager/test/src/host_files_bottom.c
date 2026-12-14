/*
 * Built into the native simulator's runner, with the host's C library.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "host_files.h"

#include <stdio.h>
#include <stdlib.h>

long jkp_host_read_file( const char *path, void *buffer, unsigned long size )
{
    FILE *file = fopen( path, "rb" );

    if( file == NULL ) {
        return -1;
    }

    long const read = (long)fread( buffer, 1, size, file );

    fclose( file );
    return read;
}

int jkp_host_write_file( const char *path, const void *data, unsigned long size )
{
    FILE *file = fopen( path, "wb" );

    if( file == NULL ) {
        return -1;
    }

    int const written = fwrite( data, 1, size, file ) == size;

    return fclose( file ) == 0 && written ? 0 : -1;
}

int jkp_host_env_set( const char *name )
{
    return getenv( name ) != NULL;
}
