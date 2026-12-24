#!/usr/bin/env python3
"""Offline dependency and packaging contracts for source and stable Arch builds.

The published -git PKGBUILD lives in the AUR, not in this source tree.
This test must also work inside a unified release archive (without .gitmodules).
"""
from pathlib import Path
import re
import shlex
import subprocess

root = Path(__file__).resolve().parents[1]
arch = root / 'packaging/arch'
stable_path = arch / 'PKGBUILD.stable.in'
stable = stable_path.read_text()
prepare = (root / 'cmake/PrepareViPERDSP.cmake').read_text()
source_setup = (root / 'cmake/SourceCheckout.cmake').read_text()
cmake = (root / 'CMakeLists.txt').read_text()
readme = (root / 'README.md').read_text()
license_text = (root / 'LICENSE').read_text()
copyright_notice = (root / 'COPYRIGHT').read_text()
third_party_notices = (root / 'THIRD-PARTY-NOTICES.md').read_text()
lifecycle = (root / 'src/viper-lifecycle.h').read_text()
backend = (arch / 'start-backend').read_text()


def require(value, reason):
    assert value, reason


def bash_array(recipe, name):
    match = re.search(rf'(?m)^{re.escape(name)}=\(([^)]*)\)', recipe)
    require(match is not None, f'{name} missing from stable PKGBUILD template')
    return set(shlex.split(match.group(1), comments=True))


# No second, stale -git PKGBUILD: the separately maintained AUR checkout is
# authoritative for its VCS source, versioning and package metadata.
require(not (arch / 'PKGBUILD').exists(), 'Obsolete development PKGBUILD reintroduced')
subprocess.run(['bash', '-n', str(stable_path)], check=True)
require(not (arch / 'install-package.sh').exists(),
        'Obsolete AUR CMake compatibility installer was reintroduced')

require('pkgname=viper4linux-re\n' in stable, 'Wrong stable package name')
require("license=('GPL-3.0-only' 'LicenseRef-ViPERDSP')" in stable,
        'Arch package must declare GPL-3.0-only plus third-party notice')
require("options=('!debug')" in stable, 'Stable package must not produce debug-symbol package')
require(license_text.startswith('GNU GENERAL PUBLIC LICENSE\nVersion 3, 29 June 2007\n'),
        'Missing GNU GPL v3 text')
require('Gerald Frank (username227)' in copyright_notice and
        'GPL-3.0-only' in copyright_notice, 'Project author and license missing')
require('Gerald Frank' in readme and 'GPL-3.0-only' in readme,
        'User-visible author/license attribution missing')
require('GPL-3.0-only' in third_party_notices and 'ViPERDSP' in third_party_notices,
        'Third-party licensing boundary missing')
runtime = {'glibc', 'libgcc', 'libstdc++', 'qt6-base', 'libx11', 'pipewire', 'ladspa', 'python'}
build = {'cmake', 'pkgconf', 'git'}  # gcc/make/binutils belong to Arch base-devel
require(runtime <= bash_array(stable, 'depends'), 'Stable runtime dependencies incomplete')
require(build <= bash_array(stable, 'makedepends'), 'Stable build dependencies incomplete')
require('gcc-libs' not in (bash_array(stable, 'depends') | bash_array(stable, 'makedepends')),
        'Retired gcc-libs metapackage must not be a stable package dependency')
for script in ('test-stable-arch.sh', 'ci-smoke-installed-package.sh'):
    install = re.search(r'(?m)^\s*pacman -Syu --noconfirm --needed ([^\n]+)$',
                        (root / 'scripts' / script).read_text())
    require(install, f'Arch dependency installation missing from {script}')
    installed = set(shlex.split(install.group(1)))
    require(runtime <= installed and 'gcc-libs' not in installed,
            f'Arch CI must install split GCC runtime dependencies in {script}')
require("conflicts=('viper4linux-re-git' 'viper4linux' 'viper4linux-git')" in stable,
        'Stable package conflicts changed')
require(not re.search(r'^\s*replaces=', stable, re.M), 'Unwanted replaces=')
require('jamesdsp' not in stable.lower().split('conflicts=(', 1)[-1].split(')', 1)[0],
        'JamesDSP must not be marked as a package conflict')

# CMake exclusively owns the build and source-checkout requirements.
require(not (root / 'install.sh').exists(),
        'Obsolete source installer was reintroduced')
require('find_package(Qt6 6.4 COMPONENTS Widgets Network REQUIRED)' in cmake,
        'Qt6 Widgets/Network CMake dependency changed')
require('Qt6::Widgets Qt6::Network' in cmake, 'Qt6 GUI link dependencies changed')
require('find_package(Threads REQUIRED)' in cmake, 'Thread dependency changed')
require('include(CTest)' in cmake and 'if(BUILD_TESTING)' in cmake,
        'Standard CMake BUILD_TESTING/CTest registration missing')
require('VIPER_BUILD_DEVELOPER_TESTS' not in cmake,
        'Retired developer test flag reintroduced')
require('VIPER_BUILD_PACKAGE_TESTS' not in cmake,
        'Obsolete custom package testing option remains')
require('#include <ladspa.h>' in (root / 'src/viper-ladspa.cpp').read_text(),
        'LADSPA interface changed; review dependency')
for required in ('find_package(Python3 REQUIRED COMPONENTS Interpreter)',
                 'rev-parse HEAD:third_party/ViPERDSP',
                 'ViPERDSP submodule revision mismatch',
                 'VIPERDSP_PREPARED_SOURCE_DIR',
                 'file(SHA256'):
    require(required in prepare, f'CMake pinned DSP preparation missing: {required}')
for required in ('VIPER_SOURCE_PREPARE_ROUTING',
                 'VIPER_SOURCE_ROUTING_TEMPLATE',
                 'VIPER_ENABLE_SOURCE_LINK_TARGET',
                 'viper_source_check', 'viper_source_links',
                 'ladspa_descriptor', 'viper_dsp_ladspa.so'):
    require(required in source_setup, f'CMake developer setup missing: {required}')

pacman = re.search(r'(?m)^sudo pacman -S --needed ([^\n]+)$', readme)
require(pacman, 'Arch source-install dependency command missing from README')
source_packages = set(shlex.split(pacman.group(1)))
require({'base-devel', 'cmake', 'git', 'pkgconf', 'ladspa', 'pipewire', 'qt6-base', 'python'} <= source_packages,
        'README source-install dependency list incomplete')

# Both stable and VCS recipes install through CMake-owned rules; the VCS
# recipe itself lives in the separately maintained AUR Git checkout.
for required in ('package() {', 'check() {', 'sha256sums=(',
                 'releases/download/v${pkgver}',
                 'ctest --test-dir "$srcdir/viper4linux-build" --output-on-failure --no-tests=error',
                 'DESTDIR="$pkgdir" cmake --install "$srcdir/viper4linux-build"',
                 '-DVIPER_ENABLE_SYSTEM_INSTALL=ON', '-DVIPER_SYSTEM_INSTALL_LAYOUT=arch',
                 '-DVIPER_SYSTEM_PACKAGE_NAME="$pkgname"'):
    require(required in stable, f'Stable PKGBUILD CMake contract missing: {required}')
for forbidden in ('VIPER_ARCH_STAGING_BACKEND', 'install-package.sh',
                  'ViPERDSP-patched', 'fix_lufs_speed.py'):
    require(forbidden not in stable, f'Legacy stable packaging path remains: {forbidden}')
require('install -Dm' not in stable, 'Stable recipe must delegate staging to CMake')
require('bash tests/check-mock.sh' not in stable,
        'Native mock checks should be invoked through CTest, not a second package runner')
require('VIPER_BUILD_PACKAGE_TESTS' not in stable,
        'Stable PKGBUILD should use default-on BUILD_TESTING, not a custom flag')
arch_ci = (root / 'scripts/test-stable-arch.sh').read_text()
require('makepkg --noconfirm --cleanbuild --nodeps' in arch_ci and
        'VIPER_BUILD_DEVELOPER_TESTS' not in arch_ci and
        'ctest --test-dir "$2"' not in arch_ci,
        'Arch release CI must run full CTest once through makepkg check()')
require('bash tests/check-developer.sh' not in arch_ci,
        'Arch release CI still invokes the legacy developer test runner')
for patch in ('fix_lufs_speed.py', 'preallocate_stereo_imager.py',
              'preallocate_multiband_compressor.py'):
    require(patch in (root / 'cmake/PrepareViPERDSP.cmake').read_text(),
            f'CMake-owned DSP patch missing: {patch}')
require('git submodule update --init --checkout' in
        (root / 'docs/DEVELOPMENT.md').read_text(),
        'Documented pinned submodule initialization missing')
modules = (root / '.gitmodules')
if modules.is_file():
    data = modules.read_text()
    require('path = third_party/ViPERDSP' in data and
            'https://github.com/likelikeslike/ViPERDSP.git' in data,
            'Pinned ViPERDSP submodule declaration changed')

# The repository deliberately does not duplicate the independently maintained
# AUR -git PKGBUILD. The maintainer confirmed a clean -git makepkg -Cf build
# using the same options and direct DESTDIR staging before adapter retirement.
system = (root / 'cmake/InstallSystem.cmake').read_text()
arch_rules = system.split('if(VIPER_SYSTEM_INSTALL_LAYOUT STREQUAL "arch")', 1)[1].split('else()', 1)[0]
require('install(FILES "${PROJECT_SOURCE_DIR}/LICENSE"' not in arch_rules,
        'Arch must not package a duplicate standard GPL license')
require('ViPERDSP-NOTICE.md' in arch_rules, 'Missing custom upstream license notice')
require('Copyright (C) 2026 Gerald Frank (username227)' in system,
        'Debian metadata must credit original author')
for required in ('src/viper_output_monitor.py',
                 'file(GLOB _viper_runtime_python', 'Missing package source:',
                 'viper4linux-output-state', 'viper4linux-output',
                 'ViPERDSP-NOTICE.md', 'v4l-cli.1', 'VIPER_SYSTEM_PACKAGE_NAME'):
    require(required in system, f'CMake install contract missing: {required}')
require('viper-output-state' in cmake, 'Native output-state binary missing from CMake')
for path in ('cmake/SourceCheckout.cmake', 'LICENSE', 'COPYRIGHT',
             'THIRD-PARTY-NOTICES.md', 'packaging/arch/viper4linux.desktop'):
    require((root / path).is_file(), f'Missing project file: {path}')
require('p.system' in lifecycle and '"/usr/bin/viper4linux-gui"' in lifecycle,
        'Native system launch mode changed')
require('p.dsp' in lifecycle and 'p.routing' in lifecycle,
        'Installed backend configuration changed')
for required in ('--fingerprint "$fingerprint"', '-u VIPER_CLEAN_INSTANCE',
                 '-u VIPER_BACKEND_FINGERPRINT',
                 'PIPEWIRE_CONFIG_DIR="$config"', '/usr/share/pipewire/filter-chain.conf',
                 '/usr/share/viper4linux/routing-config/filter-chain.conf.d'):
    require(required in backend, f'System backend contract missing: {required}')
supervisor = (root / 'src/viper_backend_supervisor.py').read_text()
require('child_env["VIPER_CLEAN_INSTANCE"] = "viperlinux-unified-v1"' in supervisor,
        'Only the actual PipeWire child may carry the marked instance identity')
require('child_env["VIPER_BACKEND_FINGERPRINT"] = fingerprint' in supervisor,
        'Backend child must inherit its verified fingerprint')
require('env=child_env' in supervisor, 'Marked environment not forwarded to PipeWire child')

require('"bin/viper4linux|viper4linux-ctl"' in (root / 'cmake/InstallSystem.cmake').read_text(),
        'Native desktop launch symlink missing')
require(not (root / 'src/viper_launcher.py').exists(), 'Retired Python launcher unexpectedly shipped')
print('PASS: native packaging uses one lifecycle controller and CMake-owned source/install rules')
