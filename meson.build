project('arkv', 'c',
  version : '0.1.0',
  default_options : ['c_std=c11', 'warning_level=2', 'optimization=2']
)

core_sources = [
  'functions/crc.c',
  'functions/KeyDir.c',
  'functions/storage.c',
]

# Main interactive CLI
executable('arkv',
  ['main.c'] + core_sources
)

# Standalone benchmark binary
executable('arkv_bench',
  ['benchmarks/bench.c'] + core_sources
)
