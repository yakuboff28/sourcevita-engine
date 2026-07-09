#ifndef __glext_h_
#define __glext_h_

#ifdef PSVITA
/* Desktop GL constants not in GLES2 that TOGLES needs */

#define GL_CLAMP_TO_BORDER             0x812D
#define GL_TEXTURE_WRAP_R              0x8072
#define GL_TEXTURE_BORDER_COLOR        0x1004
#define GL_TEXTURE_MIN_LOD             0x813A
#define GL_TEXTURE_COMPARE_MODE_ARB    0x884C
#define GL_TEXTURE_COMPARE_FUNC_ARB    0x884D
#define GL_COMPARE_R_TO_TEXTURE_ARB    0x884E
#define GL_TEXTURE_1D                  0x0DE0
#define GL_TEXTURE_3D                  0x806F
#define GL_TEXTURE_BASE_LEVEL          0x813C
#define GL_TEXTURE_MAX_LEVEL           0x813D

#define GL_FRAGMENT_PROGRAM_ARB        0x8804
#define GL_VERTEX_PROGRAM_ARB          0x8620

#define GL_ABGR_EXT                    0x8000

#define GL_BLEND_COLOR                 0x8005
#define GL_BLEND_DST                   0x8006

#define GL_ADD_SIGNED                  0x8574

#define GL_DECR_WRAP                   0x8508
#define GL_DECR_WRAP_EXT               0x8508
#define GL_INCR_WRAP                   0x8507
#define GL_INCR_WRAP_EXT               0x8507

#define GL_COLOR_ATTACHMENT0           0x8CE0
#define GL_COLOR_ATTACHMENT1           0x8CE1
#define GL_COLOR_ATTACHMENT2           0x8CE2
#define GL_COLOR_ATTACHMENT3           0x8CE3
#define GL_DEPTH24_STENCIL8            0x88F0
#define GL_DEPTH24_STENCIL8_EXT        0x88F0
#define GL_DEPTH_STENCIL               0x84F9
#define GL_DEPTH_STENCIL_EXT           0x84F9
#define GL_FRAMEBUFFER                 0x8D40
#define GL_FRAMEBUFFER_EXT             0x8D40
#define GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT_EXT       0x8CD6
#define GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT   0x8CD7
#define GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT_EXT 0x8CD7
#define GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS_EXT        0x8CD9
#define GL_FRAMEBUFFER_INCOMPLETE_FORMATS_EXT           0x8CDA
#define GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER_EXT       0x8CDB
#define GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER_EXT       0x8CDC
#define GL_FRAMEBUFFER_UNSUPPORTED_EXT                  0x8CDD
#define GL_FRAMEBUFFER_SRGB_EXT        0x8DB9
#define GL_INVALID_FRAMEBUFFER_OPERATION                0x0506
#define GL_INVALID_FRAMEBUFFER_OPERATION_EXT            0x0506

#define GL_UNSIGNED_INT_24_8_EXT       0x84FA
#define GL_UNSIGNED_INT_8_8_8_8        0x8035
#define GL_UNSIGNED_SHORT_1_5_5_5_REV  0x8C66  /* Actually GL_UNSIGNED_SHORT_5_5_5_1 is 0x8034, REV may be different */
#define GL_UNSIGNED_SHORT_4_4_4_4_REV  0x8C67

#define GL_HALF_FLOAT_ARB              0x140B
#define GL_HALF_FLOAT_OES              0x8D61
#define GL_RGB5                        0x8050
#define GL_RGB8                        0x8051
#define GL_RGBA16                      0x805B
#define GL_RGBA16F                     0x881A
#define GL_RGBA16F_ARB                 0x881A
#define GL_RGBA32F_ARB                 0x8814
#define GL_LUMINANCE8                  0x8040
#define GL_LUMINANCE8_ALPHA8           0x8045
#define GL_SLUMINANCE8                 0x8C47
#define GL_SLUMINANCE8_EXT             0x8C47
#define GL_SLUMINANCE8_ALPHA8          0x8C45
#define GL_SLUMINANCE8_ALPHA8_EXT      0x8C45
#define GL_SRGB_EXT                    0x8C40
#define GL_SRGB8_EXT                   0x8C41
#define GL_SRGB8_ALPHA8                0x8C43
#define GL_SRGB8_ALPHA8_EXT            0x8C43

#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT                0x83F0
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1             0x8C4D
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT         0x8C4D
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3             0x8C4E
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT         0x8C4E
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5             0x8C4F
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT         0x8C4F
#define GL_COMPRESSED_SRGB_S3TC_DXT1_EXT               0x8C4C

#define GL_ALREADY_SIGNALED            0x911A
#define GL_SYNC_FLUSH_COMMANDS_BIT     0x00000001
#define GL_SYNC_GPU_COMMANDS_COMPLETE  0x9117
#define GL_TIMEOUT_EXPIRED             0x911B

#define GL_PIXEL_UNPACK_BUFFER         0x88EC
#define GL_UNPACK_SKIP_PIXELS          0x0CF4
#define GL_UNPACK_SKIP_ROWS            0x0CF3

#define GL_DEBUG_OUTPUT_SYNCHRONOUS_ARB                0x8242
#define GL_DEBUG_SEVERITY_HIGH_ARB     0x9146
#define GL_DEBUG_SEVERITY_LOW_ARB      0x9148
#define GL_DEBUG_SEVERITY_MEDIUM_ARB   0x9147
#define GL_DEBUG_SOURCE_API_ARB        0x8246
#define GL_DEBUG_SOURCE_APPLICATION_ARB                0x824A
#define GL_DEBUG_SOURCE_OTHER_ARB      0x824B
#define GL_DEBUG_SOURCE_SHADER_COMPILER_ARB            0x8248
#define GL_DEBUG_SOURCE_THIRD_PARTY_ARB                0x8249
#define GL_DEBUG_SOURCE_WINDOW_SYSTEM_ARB              0x8247
#define GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR_ARB          0x824D
#define GL_DEBUG_TYPE_ERROR_ARB        0x824C
#define GL_DEBUG_TYPE_OTHER_ARB        0x8251
#define GL_DEBUG_TYPE_PERFORMANCE_ARB  0x8250
#define GL_DEBUG_TYPE_PORTABILITY_ARB  0x824F
#define GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR_ARB           0x824E

#define GL_SAMPLE_ALPHA_TO_COVERAGE    0x809E
#define GL_STENCIL_BACK_FAIL           0x8801
#define GL_STENCIL_BACK_FUNC           0x8800
#define GL_STENCIL_BACK_PASS_DEPTH_FAIL                0x8802
#define GL_STENCIL_BACK_PASS_DEPTH_PASS                0x8803
#define GL_STENCIL_FAIL                0x0B94
#define GL_STENCIL_FUNC                0x0B92
#define GL_STENCIL_PASS_DEPTH_FAIL     0x0B95
#define GL_STENCIL_PASS_DEPTH_PASS     0x0B96
#define GL_DITHER                      0x0BD0
#define GL_TEXTURE_ENV_COLOR           0x2201
#define GL_TEXTURE_ENV_MODE            0x2200
#define GL_TEXTURE_MAG_FILTER          0x2800
#define GL_ALPHA                       0x1906
#define GL_ALPHA8                      0x803C

#endif /* PSVITA */

#endif /* __glext_h_ */
