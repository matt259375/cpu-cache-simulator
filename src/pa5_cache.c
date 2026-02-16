#include "pa5_cache.h"

/*****************************************************************************
 *                      PROVIDED UTILITY FUNCTIONS                           *
 *****************************************************************************/
/*
 * checks whether x is a power of 2 (exculding zero)
 */
bool is_po2(uint64_t x)
{
    return (x != 0) && ((x & (x - 1)) == 0);
}

/*
 * computes how many bits are required to represent the given unsigned number 
 */
int64_t nbits_required(uint64_t x)
{
    int64_t r = 0;
    while(x >>= 1)
        r++;
    return r;
}

/*****************************************************************************
 *                   RECOMMENDED UTILITY FUNCTIONS                           *
 *                                                                           *
 * We recommend you implement these to make the fetch() and memory() stage   *
 * cleaner. These will not be graded, but we provide some example assertion- *
 * based tests for them in `main.c`                                          *
 *****************************************************************************/
/*
 * calculates which byte position in a cache block the address points to (i.e.,
 * extracts the byte offset into the cache block)
 */
uint64_t get_byte_offset_within_cache_block(uint64_t address)
{
    uint64_t mask = (1UL << NUM_BITS_BYTE_OFFSET_IN_BLOCK) - 1;
    return address & mask;
}

/*
 * calculates which cache set the address belongs to (i.e., extracts the set
 * index field of the address)
 */
uint64_t get_cache_set_index(uint64_t address)
{
    return (address >> NUM_BITS_BYTE_OFFSET_IN_BLOCK) & ((1UL << NUM_BITS_SET_INDEX) - 1);
}

/*
 * returns the cache block tag (i.e., extracts the tag field of the address)
 */
uint64_t get_cache_block_tag(uint64_t address)
{
    return address >> (NUM_BITS_BYTE_OFFSET_IN_BLOCK + NUM_BITS_SET_INDEX);
}

/*****************************************************************************
 *                   REQUIRED + GRADED FUNCTIONS                             *
 *****************************************************************************/
/*
 * copies a cache block's worth of data from main memory into the cache
 * 
 * inputs:
 *     block: the cache block to fill
 *     address: the memory address that the original ld/sd instruction attempted to access
 *     mem_read_byte: a function for reading one byte from memory at a specific address
 * assumptions:
 *     address will be a multiple of 8 bytes
 */
void cache_block_fill(struct cache_block *block, uint64_t address, uint8_t (*mem_read_byte)(uint64_t addr))
{
    /* align to block start */
    uint64_t base = address & ~((1UL << NUM_BITS_BYTE_OFFSET_IN_BLOCK) - 1);
    /* read entire block from memory */
    for (uint64_t i = 0; i < CACHE_BLOCK_SIZE_BYTES; i++) {
        block->data[i] = mem_read_byte(base + i);
    }
    block->tag = get_cache_block_tag(address);
    block->state = STATE_CLEAN;
}

/*
 * copies a cache block's worth of data from the cache into main memory
 * 
 * inputs:
 *     block: the cache block to write back to memory
 *     address: the memory address that the original ld/sd instruction attempted to access
 *     mem_write_byte: a function for writing one byte to memory at a specific address
 * assumptions:
 *     address will be a multiple of 8 bytes
 */
void cache_block_writeback(struct cache_block *block, uint64_t address, void (*mem_write_byte)(uint64_t addr, uint8_t data))
{
    /* compute base address of this block in memory */
    uint64_t base = address & ~((1UL << NUM_BITS_BYTE_OFFSET_IN_BLOCK) - 1);
    /* write entire block back */
    for (uint64_t i = 0; i < CACHE_BLOCK_SIZE_BYTES; i++) {
        mem_write_byte(base + i, block->data[i]);
    }
    block->state = STATE_CLEAN;
}

/*
 * reads a dword (64 bits) from the cache, performing any necessary writeback or
 * fill operations to ensure that dirty data is not lost and that the correct
 * data is accessed.
 *
 * inputs:
 *     address: the address of the dword being read
 *     mem_read_byte: a function pointer to a function that allows reading a single byte from memory
 *     mem_write_byte: a function pointer to a function that allows writing a single byte to memory
 * outputs:
 *     out: the desired dword (either coming from cache or memory)
 * assumptions:
 *     address will be a multiple of 8 bytes
 */
uint64_t cache_read(uint64_t address, uint8_t (*mem_read_byte)(uint64_t addr), void (*mem_write_byte)(uint64_t addr, uint8_t data))
{
    uint64_t idx = get_cache_set_index(address);
    struct cache_block *block = &g_cache[idx];
    uint64_t tag = get_cache_block_tag(address);

    /* handle miss and evictions */
    switch (block->state) {
        case STATE_INVALID:
            cache_block_fill(block, address, mem_read_byte);
            break;
        case STATE_CLEAN:
            if (block->tag != tag) {
                cache_block_fill(block, address, mem_read_byte);
            }
            break;
        case STATE_DIRTY:
            if (block->tag != tag) {
                uint64_t old_base =
                  (block->tag << (NUM_BITS_BYTE_OFFSET_IN_BLOCK + NUM_BITS_SET_INDEX))
                  | (idx << NUM_BITS_BYTE_OFFSET_IN_BLOCK);
                cache_block_writeback(block, old_base, mem_write_byte);
                cache_block_fill(block, address, mem_read_byte);
            }
            break;
        default:
            printf("error: unrecognized cache block state: %d\n", block->state);
            break;
    }

    /* extract data from the block */
    uint64_t offset = get_byte_offset_within_cache_block(address);
    uint64_t out = 0;
    for (uint64_t i = 0; i < 8; i++) {
        out |= ((uint64_t)block->data[offset + i]) << (8 * i);
    }
    return out;
}

/*
 * writes a dword (64 bits) to the cache, performing any necessary writeback or
 * fill operations to ensure that dirty data is not lost and that the correct
 * data is accessed.
 *
 * inputs:
 *     address: the address of the dword being written
 *     data: the dword to be written
 *     mem_read_byte: a function pointer to a function that allows reading a single byte from memory
 *     mem_write_byte: a function pointer to a function that allows writing a single byte to memory
 * assumptions: 
 *     address will be a multiple of 8 bytes
 */
void cache_write(uint64_t address, uint64_t data, uint8_t (*mem_read_byte)(uint64_t addr), void (*mem_write_byte)(uint64_t addr, uint8_t data))
{
    uint64_t idx = get_cache_set_index(address);
    struct cache_block *block = &g_cache[idx];
    uint64_t tag = get_cache_block_tag(address);

    /* handle miss and evictions */
    switch (block->state) {
        case STATE_INVALID:
            cache_block_fill(block, address, mem_read_byte);
            break;
        case STATE_CLEAN:
            if (block->tag != tag) {
                cache_block_fill(block, address, mem_read_byte);
            }
            break;
        case STATE_DIRTY:
            if (block->tag != tag) {
                uint64_t old_base =
                  (block->tag << (NUM_BITS_BYTE_OFFSET_IN_BLOCK + NUM_BITS_SET_INDEX))
                  | (idx << NUM_BITS_BYTE_OFFSET_IN_BLOCK);
                cache_block_writeback(block, old_base, mem_write_byte);
                cache_block_fill(block, address, mem_read_byte);
            }
            break;
        default:
            printf("error: unrecognized cache block state: %d\n", block->state);
            return;
    }

    /* write the dword into the cache block */
    uint64_t offset = get_byte_offset_within_cache_block(address);
    for (uint64_t i = 0; i < 8; i++) {
        block->data[offset + i] = (uint8_t)((data >> (8 * i)) & 0xFF);
    }
    block->tag = tag;
    block->state = STATE_DIRTY;
}
