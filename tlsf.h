#ifndef TLSF
#define TLSF
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#define TLSF_SLI_SHIFT 5
#define TLSF_MAX_FLS 32
#pragma pack(1)
typedef struct  block_header_t{
    struct block_header_t *next, *prev, *prev_free_block, *next_free_block;
    int size;
    bool in_use;
} block_header_t;
typedef struct TLSF_ALLOCATOR{
    block_header_t *free_list_heads[TLSF_MAX_FLS][1 << TLSF_SLI_SHIFT];
    uint32_t free_list_head_bitmap[TLSF_MAX_FLS];
    char *memory_block;
    size_t memory_block_size,avail_space;
    uint32_t free_list_bitmap;
} TLSF_ALLOCATOR;
void mapping(int size,unsigned* fl,unsigned* sl);
#define CTZ(n) __builtin_ctz((n))
int bit_after_position(int n,int position);
block_header_t* locate_free_block(TLSF_ALLOCATOR* tlsf,int size);
void insert_block(TLSF_ALLOCATOR* tlsf,block_header_t* block);
block_header_t* split_block(block_header_t* block,int size);
TLSF_ALLOCATOR* init_allocator(int block_size);
void trace_memory(TLSF_ALLOCATOR* tlsf);
void *tlsf_malloc(TLSF_ALLOCATOR* tlsf,int size);
block_header_t* merge_blocks(TLSF_ALLOCATOR* tlsf,block_header_t* block);
void tlsf_free(TLSF_ALLOCATOR* tlsf,void* ptr);
void tlsf_destroy(TLSF_ALLOCATOR* tlsf);
#endif
