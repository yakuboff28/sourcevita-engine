#!/usr/bin/env python3
"""Generate extern "C" declarations and lookup chain for all vitaGL functions."""

import subprocess
import sys
import os

# Run nm to get all defined GL symbols from the .o files
os.chdir(os.path.expanduser("~/srceng-vita"))
result = subprocess.run(
    'for f in build/vita_gl_objs/*.o; do nm "$f" 2>/dev/null; done',
    shell=True, capture_output=True, text=True
)

# Collect all text symbols starting with "gl"
symbols = set()
for line in result.stdout.splitlines():
    parts = line.strip().split()
    if len(parts) >= 3 and parts[1] == 'T' and parts[2].startswith('gl'):
        symbols.add(parts[2])

# Filter out internal symbols
exclude = {'glsl_handle_globals', 'glsl_inject_mul', 'glsl_preprocess',
           'glsl_translate_with_global', 'glsl_translate_with_shader_pair',
           'glsl_translator_process', 'glsl_translator_set_process',
           'gluBuild2DMipmaps', 'gluLookAt', 'gluPerspective', 'gluScaleImage'}

gl_funcs = sorted(s for s in symbols if s not in exclude)

# Also note: glDrawBuffers is NOT in the list
has_draw_buffers = 'glDrawBuffers' in gl_funcs
if 'glDrawBuffers' in gl_funcs:
    gl_funcs.remove('glDrawBuffers')
    print(f"// glDrawBuffers IS available in .o files (unexpected)", file=sys.stderr)
else:
    print(f"// glDrawBuffers NOT available in .o files (expected)", file=sys.stderr)

# Write the output
print("// Auto-generated from vitaGL .o symbols")
print(f"// Total: {len(gl_funcs)} functions")
print()

# -------- GL types needed --------
print("""
// ============================================================
// GL type declarations (minimal, no GL headers on Vita)
// ============================================================
typedef unsigned int   GLenum;
typedef unsigned char  GLboolean;
typedef unsigned int   GLbitfield;
typedef signed char    GLbyte;
typedef short          GLshort;
typedef int            GLint;
typedef int            GLsizei;
typedef unsigned char  GLubyte;
typedef unsigned short GLushort;
typedef unsigned int   GLuint;
typedef float          GLfloat;
typedef float          GLclampf;
typedef double         GLdouble;
typedef double         GLclampd;
typedef char           GLchar;
typedef void           GLvoid;
typedef ptrdiff_t      GLintptr;
typedef ptrdiff_t      GLsizeiptr;
typedef uint64_t       GLuint64;
typedef void *         GLsync;
""")

# -------- Macro-based extern declarations --------
print("// ============================================================")
print("// All available vitaGL functions declared as extern C")
print("// (Macro-generated for clean maintenance)")
print("// ============================================================")
print("#define VITAGL_DECL(name) extern \"C\" void name();")
for name in gl_funcs:
    print(f"VITAGL_DECL({name})")
print("#undef VITAGL_DECL")

# -------- Lookup table --------
print()
print("// ============================================================")
print("// Lookup table mapping fn name -> real vitaGL function pointer")
print("// ============================================================")
print("static void *VitaGL_LookupReal(const char *fn)")
print("{")
for name in gl_funcs:
    print(f'    if (strcmp(fn, "{name}") == 0) return (void*){name};')
print("    return NULL;")
print("}")

print(f"\n// Total GL functions: {len(gl_funcs)}", file=sys.stderr)
