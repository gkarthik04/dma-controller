`timescale 1ns/1ns
// Single-channel DMA controller: copies LEN words from SRC to DST.
module dma (
    input  wire        clk,
    input  wire        rst_n,       // active-low synchronous reset
    // register interface (CPU side)
    input  wire        reg_we,
    input  wire [2:0]  reg_addr,
    input  wire [31:0] reg_wdata,
    output reg  [31:0] reg_rdata,
    // memory interface (read data arrives one cycle after the address)
    output wire        mem_we,
    output wire [7:0]  mem_addr,
    output wire [31:0] mem_wdata,
    input  wire [31:0] mem_rdata,
    output wire        irq
);
    localparam REG_SRC = 3'd0, REG_DST = 3'd1, REG_LEN = 3'd2,
               REG_CTRL = 3'd3, REG_STATUS = 3'd4;
    localparam IDLE = 2'd0, READ = 2'd1, WRITE = 2'd2;
    localparam [9:0] MEM_WORDS = 10'd256;

    reg [1:0] state;
    reg [7:0] src, dst;
    reg [8:0] len;                  // 0 to 256 words
    reg [8:0] count;                // words copied so far
    reg       irq_en, done, error;

    wire busy  = (state != IDLE);
    wire start = reg_we && (reg_addr == REG_CTRL) && reg_wdata[0] && !busy;
    wire bad_range = ({2'b0, src} + {1'b0, len} > MEM_WORDS) ||
                     ({2'b0, dst} + {1'b0, len} > MEM_WORDS);

    assign mem_we    = (state == WRITE);
    assign mem_addr  = (state == WRITE) ? dst + count[7:0] : src + count[7:0];
    assign mem_wdata = mem_rdata;
    assign irq       = done && irq_en;

    always @(posedge clk) begin
        if (!rst_n) begin
            state <= IDLE;
            src <= 0; dst <= 0; len <= 0; count <= 0;
            irq_en <= 0; done <= 0; error <= 0;
        end else begin
            // configuration registers are locked while a transfer runs
            if (reg_we && !busy) begin
                case (reg_addr)
                    REG_SRC:  src    <= reg_wdata[7:0];
                    REG_DST:  dst    <= reg_wdata[7:0];
                    REG_LEN:  len    <= reg_wdata[8:0];
                    REG_CTRL: irq_en <= reg_wdata[1];
                    default:  ;
                endcase
            end
            // write 1 to clear the sticky status bits
            if (reg_we && reg_addr == REG_STATUS) begin
                if (reg_wdata[1]) done  <= 0;
                if (reg_wdata[2]) error <= 0;
            end
            case (state)
                IDLE: if (start) begin
                    count <= 0;
                    done  <= 0;
                    error <= 0;
                    if (bad_range)     error <= 1;
                    else if (len == 0) done  <= 1;
                    else               state <= READ;
                end
                READ: state <= WRITE;
                WRITE: begin
                    count <= count + 1'b1;
                    if (count + 1'b1 == len) begin
                        done  <= 1;
                        state <= IDLE;
                    end else
                        state <= READ;
                end
                default: state <= IDLE;
            endcase
        end
    end

    always @(*) begin
        case (reg_addr)
            REG_SRC:    reg_rdata = {24'b0, src};
            REG_DST:    reg_rdata = {24'b0, dst};
            REG_LEN:    reg_rdata = {23'b0, len};
            REG_CTRL:   reg_rdata = {30'b0, irq_en, 1'b0};
            REG_STATUS: reg_rdata = {29'b0, error, done, busy};
            default:    reg_rdata = 32'b0;
        endcase
    end
endmodule
