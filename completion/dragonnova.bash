# bash completion for dragonnova — source this or install to
#   /usr/share/bash-completion/completions/dragonnova
_dragonnova() {
    local cur prev cmd
    COMPREPLY=()
    cur="${COMP_WORDS[COMP_CWORD]}"
    prev="${COMP_WORDS[COMP_CWORD-1]}"

    # top-level commands
    local commands="run chat bench doctor models version"
    # shared options
    local opts="-m --model -t --threads -c --ctx --raw --think --temp --temperature --topp --seed --tokens --pretok --no-batch -h --help"

    # complete the subcommand (first non-option word)
    local i c=1
    for (( i=1; i < COMP_CWORD; i++ )); do
        case "${COMP_WORDS[i]}" in
            run|chat|bench|doctor|models|version) cmd="${COMP_WORDS[i]}"; break;;
        esac
    done

    if [[ -z "$cmd" ]]; then
        COMPREPLY=( $(compgen -W "$commands --help --version" -- "$cur") )
        return 0
    fi

    case "$prev" in
        -m|--model)
            COMPREPLY=( $(compgen -f -- "$cur") ); return 0;;
        -t|--threads|-c|--ctx|-n|--temp|--temperature|--topp|--seed)
            return 0;;
    esac

    case "$cmd" in
        run|chat)
            COMPREPLY=( $(compgen -W "$opts -p --prompt -n" -- "$cur") );;
        bench)
            COMPREPLY=( $(compgen -W "-m --model -t --threads -n" -- "$cur") );;
        doctor)
            COMPREPLY=( $(compgen -W "-m --model" -- "$cur") );;
        *)
            COMPREPLY=( $(compgen -W "$opts" -- "$cur") );;
    esac
    return 0
}
complete -F _dragonnova dragonnova