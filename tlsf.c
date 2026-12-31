#include "tlsf.h"
void mapping(int size,unsigned* fl,unsigned* sl){
    int _log=log2(size);
    *fl=(_log < TLSF_MAX_FLS) ? _log:TLSF_MAX_FLS-1;
    *sl=(size-(1<<*fl))*(1LL<<(TLSF_SLI_SHIFT-*fl));
}
int bit_after_position(int n,int position){
    return n&(~((1UL<<(position+1))-1));
}
void remove_block(TLSF_ALLOCATOR* tlsf,block_header_t* block,unsigned fl,unsigned sl){
    if (block->prev) block->prev->next=block->next;
    else tlsf->free_list_heads[fl][sl]=block->next;
    if (block->next) block->next->prev=block->prev;
    if (!tlsf->free_list_heads[fl][sl]) tlsf->free_list_head_bitmap[fl] &= ~(1UL << sl);
    if (!tlsf->free_list_head_bitmap[fl]) tlsf->free_list_bitmap &= ~(1UL << fl);
    block->next=block->prev=NULL;
}
block_header_t* locate_free_block(TLSF_ALLOCATOR* tlsf,int size){
    block_header_t* blk=NULL,*remaining;
    unsigned fl,sl;
    mapping(size,&fl,&sl);
    if (((tlsf->free_list_bitmap >> fl) & 1) && (tlsf->free_list_head_bitmap[fl] >> (sl+1))){
        int bit_position=CTZ(bit_after_position(tlsf->free_list_head_bitmap[fl],sl));
        blk=tlsf->free_list_heads[fl][bit_position];
        remove_block(tlsf,blk,fl,bit_position);
    }
    else if (tlsf->free_list_bitmap >> (fl+1)){
        int first_level=CTZ(bit_after_position(tlsf->free_list_bitmap,fl));
        int second_level=CTZ(tlsf->free_list_head_bitmap[first_level]);
        blk=tlsf->free_list_heads[first_level][second_level];
        remove_block(tlsf,blk,first_level,second_level);
    }
    if (blk) tlsf->avail_space-=blk->size;
    return blk;
}
void insert_block(TLSF_ALLOCATOR* tlsf,block_header_t* block){
    unsigned fl,sl;
    mapping(block->size,&fl,&sl);
    block->next=tlsf->free_list_heads[fl][sl];
    if (tlsf->free_list_heads[fl][sl]) tlsf->free_list_heads[fl][sl]->prev=block;
    tlsf->free_list_heads[fl][sl]=block;
    tlsf->free_list_bitmap |= (1UL << fl);
    tlsf->free_list_head_bitmap[fl] |= (1UL << sl);
}
block_header_t* split_block(block_header_t* block,int size){
    int remain_size=block->size-size;
    block_header_t* remaining_block=(block_header_t*)(((char*)block)+sizeof(block_header_t)+size);
    block->size=size;
    remaining_block->size=remain_size-sizeof(block_header_t);
    remaining_block->next_free_block=block->next_free_block;
    remaining_block->prev_free_block=block;
    remaining_block->in_use=0;
    remaining_block->next=remaining_block->prev=NULL;
    if (block->next_free_block) block->next_free_block->prev_free_block=remaining_block;
    block->next_free_block=remaining_block;
    return remaining_block;
}
TLSF_ALLOCATOR* init_allocator(int block_size){
    char* memory_block=malloc(block_size);
    TLSF_ALLOCATOR* tlsf=malloc(sizeof(TLSF_ALLOCATOR));
    tlsf->memory_block=memory_block;
    tlsf->memory_block_size=block_size;
    tlsf->free_list_bitmap=0;
    for (int i=0;i<TLSF_MAX_FLS;i++){
        tlsf->free_list_head_bitmap[i]=0;
        for (int j=0;j<(1<<TLSF_SLI_SHIFT);j++){ 
            tlsf->free_list_heads[i][j]=NULL;
        }
    }
    unsigned fl,sl;
    mapping(block_size,&fl,&sl);
    block_header_t* block=(block_header_t*)memory_block;
    block->size=block_size-sizeof(block_header_t);
    block->in_use=0;
    block->next_free_block=block->prev_free_block=NULL;
    block->next=block->prev=NULL;
    tlsf->avail_space=block->size;
    insert_block(tlsf,block);
    return tlsf;
}
void trace_memory(TLSF_ALLOCATOR* tlsf){
    for (int i=0;i<TLSF_MAX_FLS;i++){
        printf("[");
        for (int j=0;j<(1<<TLSF_SLI_SHIFT);j++){
            printf((j==(1<<TLSF_SLI_SHIFT)-1) ? "%p":"%p, ", tlsf->free_list_heads[i][j]);
        }
        printf(", {%32b}]\n",tlsf->free_list_head_bitmap[i]);
    }
}
void *tlsf_malloc(TLSF_ALLOCATOR* tlsf, int size){
    if (size>(int)tlsf->memory_block_size) return NULL;
    block_header_t* block=locate_free_block(tlsf,size),*remaining=NULL;
    if (!block) return NULL;
    if ((int)block->size > size && ((int)block->size-size)>(int)sizeof(block_header_t)){ 
        remaining=split_block(block,size);
        insert_block(tlsf,remaining);
        tlsf->avail_space+=remaining->size;
    }
    block->in_use=1;
    return (char*)block+sizeof(block_header_t);
}
block_header_t* merge_blocks(TLSF_ALLOCATOR* tlsf,block_header_t* block){
    unsigned fl,sl;
    block_header_t* prev=block->prev_free_block,*next=block->next_free_block;
    if (prev && !prev->in_use){
        mapping(prev->size,&fl,&sl);
        remove_block(tlsf,prev,fl,sl);
        tlsf->avail_space-=prev->size;
        prev->size+=sizeof(block_header_t)+block->size;
        prev->next_free_block=block->next_free_block;
        if (block->next_free_block) block->next_free_block->prev_free_block=prev;
        mapping(block->size,&fl,&sl);
        remove_block(tlsf,block,fl,sl);
        block=prev;
    }
    if (next && !next->in_use){
        mapping(block->size,&fl,&sl);
        remove_block(tlsf,block,fl,sl);
        block->size+=sizeof(block_header_t);
        block->next_free_block=next->next_free_block;
        if (next->next_free_block) next->next_free_block->prev_free_block=block;
        mapping(next->size,&fl,&sl);
        remove_block(tlsf,next,fl,sl);
    }
    return block;
}
void tlsf_free(TLSF_ALLOCATOR* tlsf,void* ptr){
    if (!ptr) return;
    block_header_t* block=(block_header_t*)((char*)ptr-sizeof(block_header_t));
    block->in_use=0;
    block=merge_blocks(tlsf,block);
    insert_block(tlsf,block);
    tlsf->avail_space+=block->size;
}
void tlsf_destroy(TLSF_ALLOCATOR* tlsf){
    free(tlsf->memory_block);
    free(tlsf);
}