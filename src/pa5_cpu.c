#include "pa5_cpu.h"

/*****************************************************************************
 *                      PROVIDED UTILITY FUNCTIONS                           *
 *****************************************************************************/
// extract the immediate from an instruction
uint64_t extract_immediate(uint32_t inst)
{
    uint32_t opcode = extract_bits(inst, 6, 0);
    uint64_t imm = 0;

    switch(opcode)
    {
        case RV_OPCODE_OP: return 0;

        case RV_OPCODE_OP_IMM:
        case RV_OPCODE_LOAD:
            imm = extract_bits(inst, 31, 20);
            return imm >> 11 ? (-1ul << 11) | imm : imm;

        case RV_OPCODE_STORE:
            imm = (extract_bits(inst, 31, 25) << 5) | extract_bits(inst, 11, 7);
            return imm >> 11 ? (-1ul << 11) | imm : imm;

        case RV_OPCODE_BRANCH:
            imm = (extract_bits(inst, 31, 31) << 12) | (extract_bits(inst, 7, 7) << 11) | (extract_bits(inst, 30, 25) << 5) | (extract_bits(inst, 11, 8) << 1);
            return imm >> 12 ? (-1ul << 12) | imm : imm;

        default:
            printf("error: cannot extract immediate from instruction of unknown itype\n");
            return 0;
    }
}

// extract some range of bits from an instruction (indices are right to left)
uint16_t extract_bits(uint32_t inst, uint8_t msb_idx, uint8_t lsb_idx)
{
    return (inst >> lsb_idx) & ((1u << (msb_idx - lsb_idx + 1)) - 1);
}

/*****************************************************************************
 *                   RECOMMENDED UTILITY FUNCTIONS                           *
 *                                                                           *
 * We recommend you implement these to make the fetch() and memory() stage   *
 * cleaner. These will not be graded, but feel free to define assert-based   *
 * tests for them if you like.                                               *
 *****************************************************************************/
/*
 * use the function pointer rd_fn to read the RISC-V instruction from memory at
 * the given program counter 
 */
uint32_t read_instruction(uint64_t pc, uint8_t (*rd_fn)(uint64_t addr)) {
    // read 4 bytes little-endian
    uint32_t inst = 0;
    for (int i = 0; i < 4; i++) {
        inst |= ((uint32_t)rd_fn(pc + i)) << (8 * i);
    }
    return inst;
}

uint64_t read_dword(uint64_t addr, uint8_t (*rd_fn)(uint64_t addr)) {
    // read 8 bytes little-endian
    uint64_t data = 0;
    for (int i = 0; i < 8; i++) {
        data |= ((uint64_t)rd_fn(addr + i)) << (8 * i);
    }
    return data;
}

void write_dword(uint64_t addr, uint64_t data, void (*wr_fn)(uint64_t addr, uint8_t data)) {
    // write 8 bytes little-endian
    for (int i = 0; i < 8; i++) {
        uint8_t byte = (data >> (8 * i)) & 0xFF;
        wr_fn(addr + i, byte);
    }
}

/*****************************************************************************
 *                                                                           *
 *                   REQUIRED + GRADED FUNCTIONS                             *
 *                                                                           *
 *****************************************************************************/

/*****************************************************************************
 *                                   FETCH                                   *
 *****************************************************************************/
/*
 * simulates the fetch stage
 *
 * inputs:
 *     pc: the program counter for this cycle
 *     mem_read_byte: a function pointer to a function that allows reading a single byte from memory
 * outputs:
 *     out: the outputs of the fetch stage (defined in types.h)
 * assumptions:
 *     - the pc will be a multiple of 4 bytes
 */
void pa5_fetch(uint64_t pc, uint8_t (*mem_read_byte)(uint64_t addr), struct fetch_outputs *out)
{
    // TODO: use or pass forward this stage's inputs
    // TODO: set this stage's outputs
    // fetch instruction
    out->inst = read_instruction(pc, mem_read_byte);
    // forward pc
    out->pc = pc;
}

/*****************************************************************************
 *                                  DECODE                                   *
 *****************************************************************************/
/*
 * decode the ALU operation from the instruction
 *
 * inputs:
 *     inst: the instruction to decode
 * outputs:
 *     out: the ALU operation (enums are defined in types.h)
 */
enum ALU_OP get_aluop(uint32_t inst)
{
    uint32_t opcode = extract_bits(inst, 6, 0);
    uint32_t funct3 = extract_bits(inst, 14, 12);
    uint32_t funct7 = extract_bits(inst, 31, 25);

    switch (opcode) {
        case RV_OPCODE_OP:
            switch (funct3) {
                case FUNCT3_ADD_SUB:
                    return (funct7 == FUNCT7_SUB) ? ALU_OP_SUB : ALU_OP_ADD;
                case FUNCT3_XOR: return ALU_OP_XOR;
                case FUNCT3_OR:  return ALU_OP_OR;
                case FUNCT3_AND: return ALU_OP_AND;
                default:         return ALU_OP_NONE;
            }
        case RV_OPCODE_OP_IMM:
            switch (funct3) {
                case FUNCT3_ADD_SUB: return ALU_OP_ADD; // ADDI
                case FUNCT3_XOR:     return ALU_OP_XOR; // XORI
                case FUNCT3_OR:      return ALU_OP_OR;  // ORI
                case FUNCT3_AND:     return ALU_OP_AND; // ANDI
                default:             return ALU_OP_NONE;
            }
        case RV_OPCODE_LOAD:
        case RV_OPCODE_STORE:
        case RV_OPCODE_BRANCH:
            // address or branch target calculation
            return ALU_OP_ADD;
        default:
            return ALU_OP_NONE;
    }
}

/*
 * decode the branch condition from the instruction
 *
 * inputs:
 *     inst: the instruction to decode
 * outputs:
 *     out: the branch condition (enums are defined in types.h)
 */
enum BR_COND get_br_cond(uint32_t inst)
{
    uint32_t opcode = extract_bits(inst, 6, 0);
    if (opcode != RV_OPCODE_BRANCH) return BR_COND_NEVER;
    uint32_t funct3 = extract_bits(inst, 14, 12);

    switch (funct3) {
        case FUNCT3_BEQ:  return BR_COND_EQ;
        case FUNCT3_BNE:  return BR_COND_NEQ;
        case FUNCT3_BLT:  return BR_COND_LT;
        case FUNCT3_BLTU: return BR_COND_LTU;
        case FUNCT3_BGE:  return BR_COND_GE;
        case FUNCT3_BGEU: return BR_COND_GEU;
        default:          return BR_COND_NONE;
    }
}

/*
 * simulates the decode stage
 *
 * inputs:
 *     in: the outputs of the fetch stage (that are inputs to the decode stage)
 *     gprs: x0 - x31 (the general-purpose registers) READ-ONLY
 * outputs:
 *     out: the outputs of the decode stage (defined in types.h)
 * assumptions:
 *     - there will always be NUM_GPRS elements in the gprs array
 */
void pa5_decode(const struct fetch_outputs *in, const uint64_t *gprs, struct decode_outputs *out)
{
    uint32_t inst = in->inst;
    uint32_t opcode = extract_bits(inst, 6, 0);

    // forward raw data
    out->pc = in->pc;
    out->rs1 = gprs[ extract_bits(inst, 19, 15) ];
    out->rs2 = gprs[ extract_bits(inst, 24, 20) ];
    out->imm = extract_immediate(inst);
    out->rd_idx = (enum GPR_IDX)extract_bits(inst, 11, 7);

    // defaults
    out->reg_write_en = false;
    out->mem_read_en  = false;
    out->mem_write_en = false;
    out->alu_op       = ALU_OP_NONE;
    out->br_cond      = get_br_cond(inst);
    out->wb_sel       = WB_SEL_NONE;
    out->a_sel        = A_SEL_NONE;
    out->b_sel        = B_SEL_NONE;

    switch (opcode) {
        case RV_OPCODE_OP:
            out->reg_write_en = true;
            out->wb_sel       = WB_SEL_ALU_RESULT;
            out->a_sel        = A_SEL_RS1;
            out->b_sel        = B_SEL_RS2;
            out->alu_op       = get_aluop(inst);
            break;
        case RV_OPCODE_OP_IMM:
            out->reg_write_en = true;
            out->wb_sel       = WB_SEL_ALU_RESULT;
            out->a_sel        = A_SEL_RS1;
            out->b_sel        = B_SEL_IMM;
            out->alu_op       = get_aluop(inst);
            break;
        case RV_OPCODE_LOAD:
            out->reg_write_en = true;
            out->mem_read_en  = true;
            out->wb_sel       = WB_SEL_MEM_READ_DATA;
            out->a_sel        = A_SEL_RS1;
            out->b_sel        = B_SEL_IMM;
            out->alu_op       = ALU_OP_ADD;
            break;
        case RV_OPCODE_STORE:
            out->mem_write_en = true;
            out->a_sel        = A_SEL_RS1;
            out->b_sel        = B_SEL_IMM;
            out->alu_op       = ALU_OP_ADD;
            break;
        case RV_OPCODE_BRANCH:
            out->br_cond    = get_br_cond(in->inst);
            out->a_sel        = A_SEL_PC;
            out->b_sel        = B_SEL_IMM;
            out->alu_op       = ALU_OP_ADD;
            break;
        default:
            break;
    }
}

/*****************************************************************************
 *                        ADDRESS GENERATION + EXECUTE                       *
 *****************************************************************************/
/*
 * simulates the agex stage
 *
 * inputs:
 *     in: the outputs of the decode stage
 * outputs:
 *     out: the outputs of the agex stage (defined in types.h)
 */
void pa5_agex(const struct decode_outputs *in, struct agex_outputs *out)
{
    // forward basic fields
    out->rd_idx       = in->rd_idx;
    out->wb_sel       = in->wb_sel;
    out->reg_write_en = in->reg_write_en;
    out->mem_read_en  = in->mem_read_en;
    out->mem_write_en = in->mem_write_en;
    out->pc           = in->pc;
    out->rs2          = in->rs2;

    // ALU inputs
    uint64_t a = (in->a_sel == A_SEL_PC)  ? in->pc      : in->rs1;
    uint64_t b = (in->b_sel == B_SEL_IMM) ? in->imm     : in->rs2;
    uint64_t result = 0;

    switch (in->alu_op) {
        case ALU_OP_ADD: result = a + b; break;
        case ALU_OP_SUB: result = a - b; break;
        case ALU_OP_XOR: result = a ^ b; break;
        case ALU_OP_OR:  result = a | b; break;
        case ALU_OP_AND: result = a & b; break;
        default:         result = 0;     break;
    }
    out->alu_result = result;

    // branch decision
    bool taken = false;
    switch (in->br_cond) {
        case BR_COND_EQ:  taken = (in->rs1 == in->rs2); break;
        case BR_COND_NEQ: taken = (in->rs1 != in->rs2); break;
        case BR_COND_LT:  taken = ((int64_t)in->rs1 < (int64_t)in->rs2); break;
        case BR_COND_LTU: taken = (in->rs1 < in->rs2); break;
        case BR_COND_GE:  taken = ((int64_t)in->rs1 >= (int64_t)in->rs2); break;
        case BR_COND_GEU: taken = (in->rs1 >= in->rs2); break;
        default:          taken = false; break;
    }
    out->pc_sel = taken ? PC_SEL_ALU_RESULT : PC_SEL_PC_PLUS_4;
}

/*****************************************************************************
 *                                 MEMORY                                    *
 *****************************************************************************/
/*
 * simulates the memory stage
 *
 * inputs:
 *     in: the outputs of the agex stage
 *     mem_read_byte: a function pointer to a function that allows reading a single byte from memory
 *     mem_write_byte: a function pointer to a function that allows writing a single byte to memory
 * outputs:
 *     out: the outputs of the memory stage (defined in types.h)
 * assumptions:
 *     - the memory address to access will always be a multiple of 8 bytes
 */
void pa5_mem(const struct agex_outputs *in,
    uint8_t (*mem_read_byte)(uint64_t addr),
    void (*mem_write_byte)(uint64_t addr, uint8_t data),
    struct mem_outputs *out,
    bool use_cache)
{
     // forward control and data
     out->rd_idx       = in->rd_idx;
     out->wb_sel       = in->wb_sel;
     out->pc_sel       = in->pc_sel;
     out->reg_write_en = in->reg_write_en;
     out->alu_result   = in->alu_result;
     out->pc           = in->pc;
 
     // memory access
     out->mem_rdata = 0;
     if (in->mem_read_en) {
        if (use_cache) {
            out->mem_rdata = cache_read(
                in->alu_result,
                mem_read_byte,
                mem_write_byte
            );
        } else {
            out->mem_rdata = read_dword(in->alu_result, mem_read_byte);
        }
    }
    
    if (in->mem_write_en) {
        if (use_cache) {
            cache_write(
                in->alu_result,
                in->rs2,
                mem_read_byte,
                mem_write_byte
            );
        } else {
            write_dword(in->alu_result, in->rs2, mem_write_byte);
        }
    }
}

/*****************************************************************************
 *                               WRITEBACK                                   *
 *****************************************************************************/
/*
 * simulates the writeback stage
 *
 * inputs:
 *     in: the outputs of the memory stage
 *     gprs: x0 - x31 (the general-purpose registers)
 * outputs:
 *     out: the outputs of the writeback stage (defined in types.h)
 * assumptions: 
 *     - there will always be NUM_GPRS elements in the gprs array
 */
void pa5_writeback(const struct mem_outputs *in, uint64_t *gprs, struct writeback_outputs *out)
{
    // write result to register file
    if (in->reg_write_en && in->rd_idx != X0_ZERO) {
        uint64_t wdata = (in->wb_sel == WB_SEL_MEM_READ_DATA)
                            ? in->mem_rdata
                            : in->alu_result;
        gprs[in->rd_idx] = wdata;
    }
    // update PC
    switch (in->pc_sel) {
        case PC_SEL_PC_PLUS_4:
            out->next_pc = in->pc + 4;
            break;
        case PC_SEL_ALU_RESULT:
            out->next_pc = in->alu_result;
            break;
        default:
            out->next_pc = in->pc + 4;
            break;
    }
}
