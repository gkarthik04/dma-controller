`timescale 1ns/1ns
// DMA controller connected to its memory.
module top (
    input  wire        clk,
    input  wire        rst_n,
    input  wire        reg_we,
    input  wire [2:0]  reg_addr,
    input  wire [31:0] reg_wdata,
    output wire [31:0] reg_rdata,
    output wire        irq
);
    wire        mem_we;
    wire [7:0]  mem_addr;
    wire [31:0] mem_wdata, mem_rdata;

    dma u_dma (.clk(clk), .rst_n(rst_n), .reg_we(reg_we), .reg_addr(reg_addr),
               .reg_wdata(reg_wdata), .reg_rdata(reg_rdata), .mem_we(mem_we),
               .mem_addr(mem_addr), .mem_wdata(mem_wdata), .mem_rdata(mem_rdata),
               .irq(irq));
    ram u_ram (.clk(clk), .we(mem_we), .addr(mem_addr), .wdata(mem_wdata),
               .rdata(mem_rdata));
endmodule
