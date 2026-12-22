project('DeScratch', 'cpp',
    default_options: ['buildtype=release', 'warning_level=2', 'b_lto=true', 'b_ndebug=if-release', 'cpp_std=c++17'],
    license: 'GPL-2.0',
    license_files: 'LICENSE',
    meson_version: '>=1.2.3',
    version: '4.0',
)

incdir = include_directories('vapoursynth/include', 'AviSynthPlus/avs_core/include')

cxx = meson.get_compiler('cpp')
msvc = cxx.get_id() == 'msvc'

# One library per instruction set with its own compiler flags; src/cpu.cpp chooses at runtime.
kernels = ['src/cpu.cpp', 'src/kernels_c.cpp']
simd_libs = []
cpu = host_machine.cpu_family()
if cpu in ['x86', 'x86_64']
    simd = {
        'sse2': msvc ? [] : ['-msse2'],
        'avx2': msvc ? ['/arch:AVX2'] : ['-mavx2'],
        'avx512': msvc ? ['/arch:AVX512'] : ['-mavx512f', '-mavx512bw'],
    }
    # GCC does not align the stack for 32 and 64 byte vectors on 64 bit Windows (GCC bug 54412)
    if host_machine.system() == 'windows' and cxx.get_id() == 'gcc'
        add_project_arguments('-Wa,-muse-unaligned-vector-move', language: 'cpp')
    endif
    foreach name, args: simd
        simd_libs += static_library('kernels_' + name, 'src/kernels_' + name + '.cpp',
            cpp_args: args,
            gnu_symbol_visibility: 'hidden',
            override_options: ['b_lto=false'],
            pic: true,
        )
    endforeach
elif cpu == 'aarch64'
    kernels += 'src/kernels_neon.cpp'
endif

py = import('python').find_installation(pure: false)

shared_module('descratch',
    files('src/descratch.cpp') + files(kernels),
    gnu_symbol_visibility: 'hidden',
    include_directories: incdir,
    install: true,
    install_dir: py.get_install_dir() / 'vapoursynth/plugins',
    link_with: simd_libs,
    name_prefix: '',
)

test('kernels',
    executable('kernel_test', files('test/kernel_test.cpp') + files(kernels),
        build_by_default: false,
        link_with: simd_libs,
    ),
    timeout: 300,
)
