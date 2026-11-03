project('candycrisis', 'c',
  version : '0.1',
  default_options : ['warning_level=3', 'c_std=c11'])

# Paths (as rainbowislands')
z88dk_path = '/Users/ascii/Developer/specnext/z88dk-2.4'
python = find_program(meson.current_source_dir() / '.venv/bin/python', 'python3')

# ----------------------------------------------------------------------------
# Assets: converted at build time from a Candy Crisis checkout's CandyCrisisResources/
# (meson configure -Dresources=PATH).  Nothing derived from them is in the repository.
# ----------------------------------------------------------------------------
resources = get_option('resources')
if resources == ''
  resources = run_command('sh', '-c', 'echo $HOME/Developer/opensource/CandyCrisis/CandyCrisisResources',
                          check : true).stdout().strip()
endif
assets = custom_target('assets',
  output : ['pack.bin', 'assets.h', 'loading.scr'],
  command : [python, meson.current_source_dir() / 'tools/build_assets.py',
             '-o', '@OUTDIR@', '--res', resources],
  depend_files : files('tools/build_assets.py', 'tools/next_image.py'),
  build_by_default : true,
)

common = ['main', 'draw'] # src/NAME.c, in both builds
# The game's code (src/game: the original's, notes/progress.md), in both builds; draw_stub.c is
# the trace checks' display (tools/logic_check.sh), not the game's
game = ['MTypes', 'control', 'game', 'gameticks', 'graphics', 'graymonitor', 'grays', 'hiscore',
        'level', 'moving', 'next', 'opponent', 'players', 'random', 'score', 'stubs', 'tweak',
        'victory', 'zap']

# ----------------------------------------------------------------------------
# Host build (SDL3): a software model of the Next's video, for debugging.  Run it from the
# build directory (it reads pack.bin), or set CC_PACK.
# ----------------------------------------------------------------------------
host_sources = []
foreach n : common + ['video_sdl', 'pack_host', 'lzsa2', 'input_sdl']
  host_sources += files('src' / n + '.c')
endforeach
foreach n : game
  host_sources += files('src/game' / n + '.c')
endforeach
executable('candycrisis',
  host_sources, assets[1],
  dependencies : [dependency('sdl3', required : true)],
  include_directories : ['src', 'src/game'],
  c_args : ['-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers'],
  native : true,
)

# ----------------------------------------------------------------------------
# ZX Spectrum Next build (z88dk, sdcc)
# ----------------------------------------------------------------------------
zcc = find_program(z88dk_path / 'bin/zcc', required : false)
if zcc.found()
  # Each C file compiled on its own (tools/next_cc.sh, with its header dependencies), so
  # ninja compiles them in parallel and only those that changed.
  next_cc_script = files('tools/next_cc.sh')
  next_cc = ['sh', next_cc_script, z88dk_path,
             '@DEPFILE@', '@OUTPUT@', '@INPUT@',
             '-D__Z88DK_ZXNEXT__', '-I' + meson.current_source_dir() / 'src',
             '-I' + meson.current_build_dir()]
  # The game's code is more than main memory holds: its files' code in bank 20 (linked at
  # 0x0000), bank 21 (0x4000) and bank 22 (0xc000), all mapped there by main() and kept
  # (src/next_mem.h); main memory is 0x8000-0xbfff
  next_bank = {
    'players' : 'BANK_20', 'moving' : 'BANK_20', 'graphics' : 'BANK_20', 'graymonitor' : 'BANK_20',
    'zap' : 'BANK_21', 'grays' : 'BANK_21', 'next' : 'BANK_21', 'opponent' : 'BANK_21',
    'score' : 'BANK_22',
    'control' : 'BANK_22', 'level' : 'BANK_22', 'victory' : 'BANK_22', 'tweak' : 'BANK_22',
    'random' : 'BANK_22', 'MTypes' : 'BANK_20',
  }
  next_objs = []
  foreach n : common + ['video_next', 'pack_next', 'input_next']
    next_objs += custom_target('next_' + n,
      input : 'src' / n + '.c',
      output : n + '.o',
      depfile : n + '.d',
      depends : assets, # (assets.h, before the first build has dependencies)
      depend_files : next_cc_script,
      command : next_cc + ['-I' + meson.current_source_dir() / 'src/game'],
    )
  endforeach
  foreach n : game
    next_objs += custom_target('next_game_' + n,
      input : 'src/game' / n + '.c',
      output : 'game_' + n + '.o',
      depfile : 'game_' + n + '.d',
      depends : assets,
      depend_files : next_cc_script,
      command : next_cc + ['-I' + meson.current_source_dir() / 'src/game'] +
                (n in next_bank ? ['--codeseg=' + next_bank[n], '--constseg=' + next_bank[n]] : []),
    )
  endforeach
  next_asm = files('src/unlzsa2.asm', 'src/game/control_asm.asm')

  next_link = [
    'env', 'ZCCCFG=' + z88dk_path / 'lib/config',
    'PATH=' + z88dk_path / 'bin:/usr/bin:/bin',
    zcc, '+zxn', '-startup=31', '-clib=sdcc_iy',
    '-I' + meson.current_source_dir() / 'src', '-I@OUTDIR@',
    '-pragma-define:CRT_ORG_CODE=0x8000',
    '-pragma-define:CRT_ORG_BANK_20=0x0000',
    '-pragma-define:CRT_ORG_BANK_21=0x4000',
    '-pragma-define:CRT_ORG_BANK_22=0xc000',
    '-pragma-define:REGISTER_SP=0xbfe0', # below the IM 2 vectors (video_next.c)
    '-pragma-define:CLIB_MALLOC_HEAP_SIZE=0',
    '-pragma-define:CLIB_STDIO_HEAP_SIZE=0',
    '-pragma-define:CRT_ENABLE_EIDI=0x01',
    '-pragma-define:CRT_ON_EXIT=0x10002',
  ]
  # (tools/nex_link.py: the link, then the file made round its own loader, which shows the
  # loading screen and loads the game from the file, leaving it open; the data pack after)
  nex = custom_target('cc_next',
    output : ['cc_next.nex'],
    input : next_objs + next_asm,
    depends : assets,
    depend_files : ['tools/nex_link.py', 'tools/nex_stub.asm'],
    command : [python, meson.current_source_dir() / 'tools/nex_link.py', '@OUTPUT@',
               assets[2].full_path(), assets[0].full_path(), z88dk_path / 'bin/z88dk-z80asm', '--'] +
              next_link + ['@INPUT@', '-o', '@OUTDIR@/cc_next', '-m', '-create-app', '-subtype=nex'],
    build_by_default : true,
  )
  # The stack room (the build fails below 768 bytes)
  custom_target('nex_check',
    output : ['cc_next.stack'],
    input : nex,
    command : [python, meson.current_source_dir() / 'tools/check_next_map.py',
               '@OUTDIR@/cc_next.map', '@OUTPUT@'],
    build_by_default : true,
  )
endif
