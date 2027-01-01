fish_add_path -g --append $HOME/.dotfiles/bin
fish_add_path -g --append $HOME/.local/bin
fish_add_path -g --append $HOME/.cargo/bin

if set -q SSH_CONNECTION
  set -gx EDITOR vim
else
  set -gx EDITOR nvim
end

if not set -q SSH_CONNECTION
  set -gx SSH_AUTH_SOCK $XDG_RUNTIME_DIR/ssh-agent.socket
end

set -gx FZF_DEFAULT_COMMAND "fd --type f --follow"
set -gx FZF_PREVIEW_COMMAND "cat {}"
set -gx FZF_DEFAULT_OPTS "
  --height 30%
  --reverse
  --color bg:-1,bg+:-1,hl:15,hl+:11,fg:-1,fg+:15
  --color border:0,spinner:8,header:0,info:8
  --color pointer:15,marker:15,prompt:12
"

# Start niri when logging in on the first console
if status is-login; and status is-interactive; and test "$XDG_VTNR" = 1; and not set -q WAYLAND_DISPLAY
  exec niri-session
end

function panda
  set -q argv[1]; or set argv core
  cd $HOME/dev/p2panda/p2panda/p2panda-$argv[1]
end

function git_current_branch
  git branch --show-current
end

function git_main_branch
  git symbolic-ref --short refs/remotes/origin/HEAD | string replace origin/ ''
end

if status is-interactive
  set -g fish_greeting
  set -g fish_autosuggestion_enabled 0
  set -g fish_color_error normal

  alias ga   "git add"
  alias gb   "git branch"
  alias gc   "git commit --verbose"
  alias gcm  'git checkout (git_main_branch)'
  alias gco  "git checkout"
  alias gd   "git diff"
  alias ggf  'git push --force-with-lease origin (git_current_branch)'
  alias ggg  "git add --all && git commit -m '.'"
  alias ggl  'git pull origin (git_current_branch)'
  alias ggp  'git push origin (git_current_branch)'
  alias gl   "git pull"
  alias glog "git log --oneline --decorate --graph"
  alias gst  "git status"
  alias l    "ls -lah --group-directories-first"
  alias la   "ls -lAhv --group-directories-first"
  alias ll   "ls -lh --group-directories-first"
  alias vim  "nvim"

  bind \cf forward-word
  bind \cb backward-word
  bind \cx kill-word

  if type -q fzf
    fzf --fish | source
  end
end

function fish_prompt
  if set -q SSH_CONNECTION
    echo -ns (set_color cyan) $USER@$hostname (set_color normal) :
  end

  # Last three folders of the path
  set -l path (string split / -- (string replace -r "^$HOME(?=/|\$)" '~' -- $PWD))
  echo -ns (set_color --bold blue) (string join / -- $path[-3..-1]) (set_color normal) ' '

  if set -q VIRTUAL_ENV
    echo -ns '(' (basename $VIRTUAL_ENV) ') '
  end

  if set -l branch (git symbolic-ref --short HEAD 2>/dev/null; or git rev-parse --short HEAD 2>/dev/null)
    echo -ns (set_color green) $branch
    if test -n "$(git status --porcelain 2>/dev/null | head -1)"
      echo -ns (set_color red) ' ⚡'
    else
      echo -ns ' ✔'
    end
  end

  echo -s (set_color normal)
  echo -ns (set_color 808080) '$ ' (set_color normal)
end
