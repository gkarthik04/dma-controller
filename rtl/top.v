`timescale 1ns/1ns
// DMA controller connected to its memory.
module top (
    input  wire        clk,
    input  wire        rst_n,
    input  wire        psel,
    input  wire        penable,
    input  wire        pwrite,
    input  wire [7:0]  paddr,
    input  wire [31:0] pwdata,
    output wire [31:0] prdata,
    output wire        pready,
    output wire        pslverr,
    output wire        irq
);
    wire        mem_we;
    wire [7:0]  mem_addr;
    wire [31:0] mem_wdata, mem_rdata;

    dma u_dma (.clk(clk), .rst_n(rst_n), .psel(psel), .penable(penable),
               .pwrite(pwrite), .paddr(paddr), .pwdata(pwdata), .prdata(prdata),
               .pready(pready), .pslverr(pslverr), .mem_we(mem_we),
               .mem_addr(mem_addr), .mem_wdata(mem_wdata), .mem_rdata(mem_rdata),
               .irq(irq));
    ram u_ram (.clk(clk), .we(mem_we), .addr(mem_addr), .wdata(mem_wdata),
               .rdata(mem_rdata));
endmodule
