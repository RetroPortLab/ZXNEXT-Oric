module hdmi_tx #(parameter real VIDEO_RATE = 0, parameter VIDEO_RATE_HZ = 0, parameter AUDIO_RATE = 0, parameter VIC = 0)
(input clk, input [6:0] vic, input reset, input [23:0] rgb_in, input de_in, hs_in, vs_in, input audio_ce, input [15:0] audio_l, audio_r, input dvi_mode,
 output [9:0] tmds0, tmds1, tmds2);
assign tmds0 = 0; assign tmds1 = 0; assign tmds2 = 0;
endmodule
