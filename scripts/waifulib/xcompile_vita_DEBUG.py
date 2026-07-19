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

		conf.environ['CC'] = toolchain_prefix + 'gcc'
		conf.environ['CXX'] = toolchain_prefix + 'g++'
		conf.environ['STRIP'] = toolchain_prefix + 'strip'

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

		conf.env.LINKFLAGS += [
			'--sysroot=%s' % sysroot,
			'-Wl,-q',
			'-Wl,--no-warn-mismatch',
			'-specs=' + os.path.join(vitasdk, 'lib', 'gcc', 'arm-vita-eabi', '15.2.0', 'sync-dmb.specs'),
		]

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

		conf.msg('Vita SDK', '%s' % vitasdk)
		conf.msg('Toolchain', toolchain_bin)

	MACRO_TO_DESTOS = OrderedDict({ '__vita__' : 'vita' })
	for k in c_config.MACRO_TO_DESTOS:
		MACRO_TO_DESTOS[k] = c_config.MACRO_TO_DESTOS[k]
	c_config.MACRO_TO_DESTOS = MACRO_TO_DESTOS
