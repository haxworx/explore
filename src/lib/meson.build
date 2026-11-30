explore_model = static_library('explore_model',
  'explore_directory.c',
  'explore_job.c',
  'explore_watch.c',
  'explore_settings.c',
  'explore_file_ops.c',
  'explore_thumbnail.c',
  'explore_transfer.c',
  'explore_trash.c',
  dependencies: [elementary, eio, efreet],
)
explore_model_dep = declare_dependency(
  link_with: explore_model,
  include_directories: include_directories('.'),
  dependencies: [eio, efreet],
)
