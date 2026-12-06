#compdef dragonnova
# zsh completion for dragonnova — install to
#   /usr/share/zsh/site-functions/_dragonnova
_dragonnova() {
    local -a commands
    commands=(
        'run:generate text from a prompt'
        'chat:interactive multi-turn chat'
        'bench:benchmark decode speed across thread counts'
        'doctor:check engine, model and toolchain'
        'models:list installed models'
        'version:print version'
    )
    _arguments -C \
        '(- *)--version[print version]' \
        '(- *)--help[show help]' \
        '1: :->command' \
        '*:: :->args'

    case $state in
        command)
            _describe -t commands 'dragonnova command' commands
            ;;
        args)
            case $words[1] in
                run|chat)
                    _arguments \
                        '(-m --model)'{-m,--model}'[path to .asmbin model]:model file:_files' \
                        '(-t --threads)'{-t,--threads}'[CPU threads]:threads:' \
                        '(-c --ctx)'{-c,--ctx}'[context length]:ctx:' \
                        '(-p --prompt)'{-p,--prompt}'[prompt text]:prompt:' \
                        '(-n)'{-n}'[max tokens]:tokens:' \
                        '--raw[no Qwen3 chat template]' \
                        '--think[enable think mode]' \
                        '--temp[temperature]:temp:' \
                        '--topp[top-p]:topp:' \
                        '--seed[PRNG seed]:seed:'
                    ;;
                bench)
                    _arguments \
                        '(-m --model)'{-m,--model}'[model file]:model file:_files' \
                        '(-t --threads)'{-t,--threads}'[threads]:threads:' \
                        '(-n)'{-n}'[tokens]:tokens:'
                    ;;
                doctor)
                    _arguments '(-m --model)'{-m,--model}'[model file]:model file:_files'
                    ;;
            esac
            ;;
    esac
}
_dragonnova "$@"