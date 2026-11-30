explore_edje_cc = find_program('edje_cc')
explore_edje_shell = find_program('sh')
explore_edje_command = '"$1" -id "$2" "$3" "$4" && chmod a+r "$4"'

foreach theme : ['default', 'midnight', 'atelier']
  subdir(theme)
endforeach
