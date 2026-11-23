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
  output : ['pack.bin', 'assets.h', 'loading.scr', 'sfx_data.h', 'pack_base.bin', 'candy.dat'],
  command : [python, meson.current_source_dir() / 'tools/build_assets.py',
             '-o', '@OUTDIR@', '--res', resources, '--demo-limit', get_option('demo_limit').to_string()],
  depend_files : files('tools/build_assets.py', 'tools/next_image.py', 'tools/mod2s3m.py', 'tools/s3m_prep.py',
                       'tools/sfx_ay.py', 'src/img/bitbymonster.png'),
  build_by_default : true,
)

# The version, X.Y.Z from git (tools/version.py, CLAUDE.md "Versions"): version.h made each
# build, rewritten only when it changes (only menu.c includes it)
version_h = vcs_tag(
  command : [python, meson.current_source_dir() / 'tools/version.py'],
  input : 'src/version.h.in',
  output : 'version.h',
  fallback : '0.0.0',
)

# CC_DEV: 1 in a development build (0.0.Z: main, or any branch not a release's), 0 in a
# release's - for test settings left out of releases (dev.h; rewritten only when it changes)
dev_h = vcs_tag(
  command : [python, meson.current_source_dir() / 'tools/version.py', '--dev'],
  input : 'src/dev.h.in',
  output : 'dev.h',
  fallback : '1',
)

common = ['main', 'draw', 'draw_column', 'input', 'keys', 'config', 'menu', 'balloon', 'glow', 'ending'] # src/NAME.c, in both builds
# The game's code (src/game: the original's, notes/progress.md), in both builds; draw_stub.c is
# the trace checks' display (tools/logic_check.sh), not the game's
game = ['MTypes', 'control', 'game', 'gameticks', 'graphics', 'graymonitor', 'grays', 'hiscore',
        'level', 'chunks', 'moving', 'next', 'opponent', 'pause', 'players', 'random', 'score', 'stubs',
        'tweak', 'tutorial', 'victory', 'zap']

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
  host_sources, assets[1], version_h, dev_h,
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
  dl_conf = configuration_data()
  dl_conf.set_quoted('DOWNLOAD_HOST', get_option('download_host'))
  dl_conf.set('DOWNLOAD_PORT', get_option('download_port'))
  dl_conf.set_quoted('DOWNLOAD_PATH', get_option('download_path'))
  configure_file(output : 'download_cfg.h', configuration : dl_conf)
  next_cc = ['sh', next_cc_script, z88dk_path,
             '@DEPFILE@', '@OUTPUT@', '@INPUT@',
             '-D__Z88DK_ZXNEXT__', '-I' + meson.current_source_dir() / 'src',
             '-I' + meson.current_source_dir() / 'lib/zxnet',
             '-I' + meson.current_build_dir()]
  # The game's code is more than main memory holds (src/next_mem.h): its files' code in bank 20
  # (linked at 0x0000) and bank 21 (0x4000), mapped there by main() and kept; and in the
  # switchable banks 22 and 23 (both at 0xc000), each mapped while its code runs, through stubs
  # (tools/far_stubs.py, src/far_call.asm).  Main memory is 0x8000-0xbfff.  A bank's constants
  # are with its code, but for score.c's (its digits' list, read by draw.c whatever is mapped)
  next_bank = {
    'players' : 'BANK_20', 'moving' : 'BANK_20', 'graphics' : 'BANK_20', 'graymonitor' : 'BANK_20',
    'MTypes' : 'BANK_20',
    'zap' : 'BANK_21', 'grays' : 'BANK_21', 'next' : 'BANK_21', 'opponent' : 'BANK_21',
    'control' : 'BANK_22', 'chunks' : 'BANK_22', 'pause' : 'BANK_22', 'tweak' : 'BANK_22', 'random' : 'BANK_22', 'score' : 'BANK_22',
    'level' : 'BANK_23', 'victory' : 'BANK_3', 'hiscore' : 'BANK_23',
    'video_load_next' : 'BANK_23', 'music_far' : 'BANK_22', 'sound_next' : 'BANK_22',
    'draw_column' : 'BANK_23',
    'keys' : 'BANK_18', 'config' : 'BANK_18', 'pack_open' : 'BANK_18', 'menu' : 'BANK_18', # (the front end's)
    'tutorial' : 'BANK_19', 'balloon' : 'BANK_19', 'glow' : 'BANK_19', # (the tutorial's, with its tables and font; the hints' glow)
    'ending' : 'BANK_3', 'download' : 'BANK_3', # (the end of the game's, and the demo's download: lib/zxnet is there too)
  }
  next_platform = ['video_next', 'video_load_next', 'pack_next', 'pack_open', 'input_next', 'music_next', 'music_far',
                   'sound_next', 'download'] # (in src/)
  far_page = { 'BANK_3' : '6', 'BANK_18' : '36', 'BANK_19' : '38', 'BANK_22' : '44', 'BANK_23' : '46' }
  far_files = []
  foreach n, b : next_bank
    if b in far_page
      far_files += [far_page[b] + ':' + meson.current_source_dir() /
                    (n in next_platform or n in common ? 'src' : 'src/game') / n + '.c']
    endif
  endforeach
  far = custom_target('far_stubs',
    output : ['far_names.h', 'far_stubs.asm'],
    input : files('tools/far_stubs.py'),
    command : [python, '@INPUT@', '@OUTDIR@', '--group', '38', '--group', '6'] + far_files, # (banks 19's and 3's files call each other directly)
    depend_files : files('src/game/control.c', 'src/game/tweak.c', 'src/game/random.c', 'src/game/pause.c',
                         'src/game/score.c', 'src/game/level.c', 'src/game/victory.c',
                         'src/game/hiscore.c', 'src/video_load_next.c', 'src/music_far.c',
                         'src/sound_next.c', 'src/draw_column.c', 'src/keys.c', 'src/config.c', 'src/menu.c',
                         'src/game/tutorial.c', 'src/balloon.c', 'src/glow.c', 'src/ending.c', 'src/pack_open.c',
                         'src/download.c'),
  )
  next_objs = []
  foreach n : common + next_platform
    next_objs += custom_target('next_' + n,
      input : 'src' / n + '.c',
      output : n + '.o',
      depfile : n + '.d',
      depends : [assets, far, version_h, dev_h], # (assets.h, version.h, dev.h, before the first build has dependencies)
      depend_files : next_cc_script,
      command : next_cc + ['-I' + meson.current_source_dir() / 'src/game'] +
                (n in next_bank ? ['--codeseg=' + next_bank[n], '--constseg=' + next_bank[n]] : []) +
                (next_bank.get(n, '') in ['BANK_3', 'BANK_18', 'BANK_19'] ? ['--bss=' + next_bank[n]] : []) + # (the front end's own, the tutorial's, the ending's)
                (n in next_bank and next_bank[n] in far_page ? ['-DFAR_BANKED', '-DFAR_' + n] : []) +
                (get_option('force_hz') != 0 ? ['-DCC_FORCE_HZ=' + get_option('force_hz').to_string()] : []),
    )
  endforeach
  # The music (src/next_mem.h): s3mplay's replayer, mixer and loader (src/s3m/) and the engine
  # around them, each in the music's pages with its data (next_cc.sh --bss), compiled for speed
  # but the loader
  music_files = {
    'src/s3m/mixer.c' : ['PAGE_48', true], 'src/music_engine.c' : ['PAGE_48', true],
    'src/sfx_engine.c' : ['PAGE_48', true],
    'src/s3m/s3m.c' : ['BANK_25', true],
    'src/s3m/s3m_load.c' : ['PAGE_49', false], 'src/music_load.c' : ['PAGE_49', false],
  }
  foreach f, how : music_files
    n = f.split('/')[-1].split('.')[0]
    next_objs += custom_target('next_music_' + n,
      input : f,
      output : 'music_' + n + '.o',
      depfile : 'music_' + n + '.d',
      depends : [assets, far],
      depend_files : next_cc_script,
      command : next_cc + ['-I' + meson.current_source_dir() / 'src/s3m',
                           '--codeseg=' + how[0], '--constseg=' + how[0], '--bss=' + how[0]] +
                (how[1] ? ['--fast'] : []),
    )
  endforeach
  # lib/zxnet (the download's networking): in bank 3 with its data (src/download.c)
  next_objs += custom_target('next_zxnet',
    input : 'lib/zxnet/zxnet.c',
    output : 'zxnet.o',
    depfile : 'zxnet.d',
    depend_files : next_cc_script,
    command : next_cc + ['--codeseg=BANK_3', '--constseg=BANK_3', '--bss=BANK_3', '-DZXNET_FRAMES=0'], # (the game has no ROM frame counter)
  )
  foreach n : game
    next_objs += custom_target('next_game_' + n,
      input : 'src/game' / n + '.c',
      output : 'game_' + n + '.o',
      depfile : 'game_' + n + '.d',
      depends : [assets, far],
      depend_files : next_cc_script,
      command : next_cc + ['-I' + meson.current_source_dir() / 'src/game'] +
                (n in next_bank ? ['--codeseg=' + next_bank[n]] : []) +
                (n in next_bank and n != 'score' ? ['--constseg=' + next_bank[n]] : []) +
                (n in ['hiscore', 'chunks', 'tutorial'] ? ['--bss=' + next_bank[n]] : []) + # (their tables: only their code uses them)
                (n in next_bank and next_bank[n] in far_page ? ['-DFAR_BANKED', '-DFAR_' + n] : []),
    )
  endforeach
  next_asm = files('src/unlzsa2.asm', 'src/draw_asm.asm', 'src/game/control_asm.asm', 'src/far_call.asm',
                   'src/music_isr.asm', 'src/s3m/mix.asm', 'src/sfx_frame.asm', 'src/game/zap_asm.asm',
                   'src/game/bcd_asm.asm', 'src/game/players_asm.asm', 'src/input_asm.asm', 'src/game/random_asm.asm',
                   'src/draw_column_asm.asm', 'src/bank_data.asm', 'src/glow_asm.asm')

  next_link = [
    'env', 'ZCCCFG=' + z88dk_path / 'lib/config',
    'PATH=' + z88dk_path / 'bin:/usr/bin:/bin',
    zcc, '+zxn', '-startup=31', '-clib=sdcc_iy',
    '-I' + meson.current_source_dir() / 'src', '-I@OUTDIR@',
    '-pragma-define:CRT_ORG_CODE=0x8000',
    '-pragma-define:CRT_ORG_BANK_3=0xc000', # the end of the game's (src/next_mem.h)
    '-pragma-define:CRT_ORG_BANK_18=0xc000', # the front end's (src/next_mem.h)
    '-pragma-define:CRT_ORG_BANK_19=0xc000', # the tutorial's
    '-pragma-define:CRT_ORG_BANK_20=0x0000',
    '-pragma-define:CRT_ORG_BANK_21=0x4000',
    '-pragma-define:CRT_ORG_BANK_22=0xc000',
    '-pragma-define:CRT_ORG_BANK_23=0xc000',
    '-pragma-define:CRT_ORG_PAGE_48=0x6000', # the music's (src/next_mem.h)
    '-pragma-define:CRT_ORG_PAGE_49=0x6000',
    '-pragma-define:CRT_ORG_BANK_25=0x0000',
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
    input : next_objs + next_asm + [far[1]],
    depends : assets,
    depend_files : ['tools/nex_link.py', 'tools/nex_stub.asm'],
    command : [python, meson.current_source_dir() / 'tools/nex_link.py', '@OUTPUT@',
               assets[2].full_path(), assets[4].full_path(), z88dk_path / 'bin/z88dk-z80asm', '--'] +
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
  custom_target('nex_sdcard',
    output : ['cc_next.sdcard'],
    input : nex,
    command : [python, meson.current_source_dir() / 'tools/sdcard_copy.py', '@INPUT@',
               get_option('sdcard'), get_option('sdcard_dest'), get_option('jnext'), '@OUTPUT@'],
    build_by_default : true,
  )
endif
