from waflib import Logs
from waflib.Tools import c_config
from collections import OrderedDict
import os

def options(opt):
	vita = opt.add_option_group('PS Vita options')
	vita.add_option('--vita', action='store_true', dest='VITA', default=False,
		help='enable building for PS Vita')

def configure(conf):
	if conf.options.VITA:
		vitasdk = os.getenv('VITASDK')
		if not vitasdk:
			conf.fatal('Set VITASDK environment variable pointing to the root of Vita SDK!')

		toolchain_bin = os.path.join(vitasdk, 'bin')
		toolchain_prefix = os.path.join(toolchain_bin, 'arm-vita-eabi-')
		sysroot = os.path.join(vitasdk, 'arm-vita-eabi')

		import sys
		ext = '.exe' if sys.platform == 'win32' else ''
		conf.environ['CC'] = toolchain_prefix + 'gcc' + ext
		conf.environ['CXX'] = toolchain_prefix + 'g++' + ext
		conf.environ['STRIP'] = toolchain_prefix + 'strip' + ext

		conf.env.CC = [toolchain_prefix + 'gcc' + ext]
		conf.env.CXX = [toolchain_prefix + 'g++' + ext]
		conf.env.COMPILER_CC = 'gcc'
		conf.env.COMPILER_CXX = 'g++'

		conf.env.CFLAGS += [
			'-march=armv7-a', '-mtune=cortex-a9', '-mfpu=neon', '-mfloat-abi=hard',
			'-fsigned-char', '-fno-PIC', '-fno-PIE',
			'--sysroot=%s' % sysroot,
		]

		conf.env.CXXFLAGS += [
			'-march=armv7-a', '-mtune=cortex-a9', '-mfpu=neon', '-mfloat-abi=hard',
			'-fsigned-char', '-fno-PIC', '-fno-PIE', '-std=c++11', '-fpermissive', '-fno-exceptions',
			'--sysroot=%s' % sysroot,
		]

		# Detect GCC version for optional specs path
		gcc_ver_dirs = os.listdir(os.path.join(vitasdk, 'lib', 'gcc', 'arm-vita-eabi'))
		gcc_ver = gcc_ver_dirs[0] if gcc_ver_dirs else '10.3.0'
		specs_file = os.path.join(vitasdk, 'lib', 'gcc', 'arm-vita-eabi', gcc_ver, 'sync-dmb.specs')

		linkflags = [
			'--sysroot=%s' % sysroot,
			'-Wl,-q',
			'-Wl,--export-dynamic',
			'-Wl,--no-warn-mismatch',
			'-lc',
		]
		if os.path.isfile(specs_file):
			linkflags.append('-specs=' + specs_file)

		conf.env.LINKFLAGS += linkflags

		conf.env.LDFLAGS += [
			'-march=armv7-a',
		]

		conf.env.INCLUDES += [
			os.path.join(sysroot, 'include'),
			os.path.join(vitasdk, 'arm-vita-eabi', 'include'),
		]

		conf.env.LIBPATH += [
			os.path.join(sysroot, 'lib'),
		]

		conf.env.HAVE_M = True
		conf.env.LIB_M = ['m']

		conf.env.DEST_OS = 'vita'
		conf.env.DEST_CPU = 'arm'
		conf.env.DEST_BINFMT = 'elf'

		# On Windows, force gcc (not msvc) as the preferred C/C++ compiler
		from waflib.Tools import compiler_c, compiler_cxx
		if 'win32' in compiler_c.c_compiler and 'gcc' in compiler_c.c_compiler['win32']:
			compiler_c.c_compiler['win32'].remove('gcc')
			compiler_c.c_compiler['win32'].insert(0, 'gcc')
		if 'win32' in compiler_cxx.cxx_compiler and 'g++' in compiler_cxx.cxx_compiler['win32']:
			compiler_cxx.cxx_compiler['win32'].remove('g++')
			compiler_cxx.cxx_compiler['win32'].insert(0, 'g++')

		conf.msg('Vita SDK', '%s' % vitasdk)
		conf.msg('Toolchain', toolchain_bin)

	MACRO_TO_DESTOS = OrderedDict({ '__vita__' : 'vita' })
	for k in c_config.MACRO_TO_DESTOS:
		MACRO_TO_DESTOS[k] = c_config.MACRO_TO_DESTOS[k]
	c_config.MACRO_TO_DESTOS = MACRO_TO_DESTOS
