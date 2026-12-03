`timescale 1ns/1ns
// Round-robin arbiter: grants the first requester after the last one served.
module rr_arbiter (
    input  wire [3:0] req,
    input  wire [1:0] last,
    output reg        grant_valid,
    output reg  [1:0] grant
);
    integer i;
    reg [1:0] idx;
    always @(*) begin
        grant_valid = 1'b0;
        grant       = 2'd0;
        // scan from lowest priority to highest so the highest one wins
        for (i = 4; i >= 1; i = i - 1) begin
            idx = last + i[1:0];
            if (req[idx]) begin
                grant_valid = 1'b1;
                grant       = idx;
            end
        end
    end
endmodule
