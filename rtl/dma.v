`timescale 1ns/1ns
// 4-channel DMA controller with an APB register interface.
// Channels share one memory port and take turns, one word at a time.
module dma (
    input  wire        clk,
    input  wire        rst_n,       // active-low synchronous reset
    // APB slave interface (CPU side)
    input  wire        psel,
    input  wire        penable,
    input  wire        pwrite,
    input  wire [7:0]  paddr,       // byte address
    input  wire [31:0] pwdata,
    output reg  [31:0] prdata,
    output wire        pready,
    output wire        pslverr,
    // memory interface (read data arrives one cycle after the address)
    output wire        mem_we,
    output wire [7:0]  mem_addr,
    output wire [31:0] mem_wdata,
    input  wire [31:0] mem_rdata,
    output wire        irq
);
    // channel n registers start at byte address n * 0x20
    localparam REG_SRC = 3'd0, REG_DST = 3'd1, REG_LEN = 3'd2,
               REG_CTRL = 3'd3, REG_STATUS = 3'd4;
    localparam [7:0] ADDR_IRQ_STATUS = 8'h80;   // read only, one bit per channel
    localparam IDLE = 2'd0, READ = 2'd1, WRITE = 2'd2;
    localparam [9:0] MEM_WORDS = 10'd256;

    reg [7:0] src [0:3];
    reg [7:0] dst [0:3];
    reg [8:0] len [0:3];
    reg [8:0] count [0:3];          // words copied so far
    reg [3:0] busy, done, error, irq_en;

    // ---------------- APB decode ----------------
    wire [1:0] ch      = paddr[6:5];
    wire [2:0] regno   = paddr[4:2];
    wire       aligned = (paddr[1:0] == 2'b00);
    wire       is_chan = !paddr[7] && aligned && (regno <= REG_STATUS);
    wire       is_irqs = (paddr == ADDR_IRQ_STATUS);
    wire       access  = psel && penable;
    wire       wr      = access && pwrite && is_chan;
    wire       cfg_wr  = wr && !busy[ch];       // locked while the channel runs
    wire       start   = cfg_wr && (regno == REG_CTRL) && pwdata[0];
    wire       bad_range = ({2'b0, src[ch]} + {1'b0, len[ch]} > MEM_WORDS) ||
                           ({2'b0, dst[ch]} + {1'b0, len[ch]} > MEM_WORDS);

    assign pready  = 1'b1;                      // no wait states
    assign pslverr = access && !(is_chan || (is_irqs && !pwrite));
    assign irq     = |(done & irq_en);

    // ---------------- transfer engine ----------------
    reg  [1:0] state;
    reg  [1:0] cur;                 // channel being served
    reg  [1:0] last;                // last channel served
    wire       finishing = (state == WRITE) && (count[cur] + 1'b1 == len[cur]);
    wire [3:0] req = busy & ~(finishing ? (4'b0001 << cur) : 4'b0000);
    wire       grant_valid;
    wire [1:0] grant;

    rr_arbiter u_arb (.req(req), .last(state == WRITE ? cur : last),
                      .grant_valid(grant_valid), .grant(grant));

    assign mem_we    = (state == WRITE);
    assign mem_addr  = (state == WRITE) ? dst[cur] + count[cur][7:0]
                                        : src[cur] + count[cur][7:0];
    assign mem_wdata = mem_rdata;

    integer n;
    always @(posedge clk) begin
        if (!rst_n) begin
            state <= IDLE; cur <= 0; last <= 2'd3;
            busy <= 0; done <= 0; error <= 0; irq_en <= 0;
            for (n = 0; n < 4; n = n + 1) begin
                src[n] <= 0; dst[n] <= 0; len[n] <= 0; count[n] <= 0;
            end
        end else begin
            if (cfg_wr) begin
                case (regno)
                    REG_SRC:  src[ch]    <= pwdata[7:0];
                    REG_DST:  dst[ch]    <= pwdata[7:0];
                    REG_LEN:  len[ch]    <= pwdata[8:0];
                    REG_CTRL: irq_en[ch] <= pwdata[1];
                    default:  ;
                endcase
            end
            // write 1 to clear the sticky status bits
            if (wr && regno == REG_STATUS) begin
                if (pwdata[1]) done[ch]  <= 1'b0;
                if (pwdata[2]) error[ch] <= 1'b0;
            end
            if (start) begin
                count[ch] <= 0;
                done[ch]  <= 1'b0;
                error[ch] <= 1'b0;
                if (bad_range)         error[ch] <= 1'b1;
                else if (len[ch] == 0) done[ch]  <= 1'b1;
                else                   busy[ch]  <= 1'b1;
            end
            case (state)
                IDLE: if (grant_valid) begin
                    cur   <= grant;
                    state <= READ;
                end
                READ: state <= WRITE;
                WRITE: begin
                    count[cur] <= count[cur] + 1'b1;
                    last       <= cur;
                    if (finishing) begin
                        busy[cur] <= 1'b0;
                        done[cur] <= 1'b1;
                    end
                    if (grant_valid) begin
                        cur   <= grant;
                        state <= READ;
                    end else
                        state <= IDLE;
                end
                default: state <= IDLE;
            endcase
        end
    end

    // ---------------- register read ----------------
    always @(*) begin
        prdata = 32'b0;
        if (is_irqs)
            prdata = {28'b0, done & irq_en};
        else if (is_chan)
            case (regno)
                REG_SRC:    prdata = {24'b0, src[ch]};
                REG_DST:    prdata = {24'b0, dst[ch]};
                REG_LEN:    prdata = {23'b0, len[ch]};
                REG_CTRL:   prdata = {30'b0, irq_en[ch], 1'b0};
                REG_STATUS: prdata = {29'b0, error[ch], done[ch], busy[ch]};
                default:    prdata = 32'b0;
            endcase
    end
endmodule
