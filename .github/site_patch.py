from pathlib import Path

path = Path("website/index.html")
html = path.read_text(encoding="utf-8")


def replace_one(old, new):
    global html
    count = html.count(old)
    if count != 1:
        raise SystemExit(f"expected 1 match, got {count}: {old[:80]!r}")
    html = html.replace(old, new)


replace_one(
    '<h2 id="install-title">One script, one feature picker</h2>',
    '<h2 id="install-title">One script, one walkthrough</h2>',
)

replace_one(
    '<p>Cuterfish runs on x86_64 Linux with systemd and a Wayland-capable GPU. The installer is one script: it downloads only the files of the features you pick, plus pre-built packages for them on <strong>Debian 13</strong> and Cutefish (nothing is built from source), or their sources on other distributions (git and a supported package manager: pacman, apt, dnf or zypper).</p>',
    '<p>Cuterfish runs on x86_64 Linux with systemd and a Wayland-capable GPU. The installer is one script: it shows a walkthrough, downloads only the files of the features you pick, plus pre-built packages for them on <strong>Debian 13</strong> and Cutefish (nothing is built from source), or their sources on other distributions (git and a supported package manager: pacman, apt, dnf or zypper).</p>',
)

replace_one(
    '<p>No clone needed. First run shows every feature with <code>[x]</code> on the defaults. Type a number to toggle, <code>a</code> for all, <code>n</code> for none, <code>d</code> for defaults, <code>i</code> to install.</p>',
    '<p>No clone needed. This starts the walkthrough: it lists every feature with a short note and the defaults marked <code>[x]</code>. Type numbers or names to pick or unpick features (<code>1 3 7</code> or <code>1,3,7</code>), <code>a</code> for all, <code>n</code> for none, <code>d</code> for defaults, <code>s</code> to show details, <code>i</code> to review, <code>q</code> to quit. It then lists your picks again and asks you to confirm before it changes anything.</p>',
)

old_steps = '''                <h4>Or pick features directly</h4>
                <pre class="code"><code>curl -fsSL https://6erk.github.io/cuterfish/install.sh | bash -s -- --default
~/.local/share/cuterfish/install.sh --list         <span class="c"># what is installed</span>
~/.local/share/cuterfish/install.sh --all          <span class="c"># everything</span>
~/.local/share/cuterfish/install.sh --features spotlight,aeri
~/.local/share/cuterfish/install.sh --remove aeri  <span class="c"># remove again</span>
~/.local/share/cuterfish/install.sh --dry-run --all  <span class="c"># the plan only</span></code></pre>'''

new_steps = '''                <h4>Run it again with a short command</h4>
                <pre class="code"><code>cuterfish                       <span class="c"># walkthrough again</span>
cuterfish --help                <span class="c"># every feature flag and what it bundles</span>
cuterfish --list                <span class="c"># what is installed</span>
cuterfish --all                 <span class="c"># everything</span>
cuterfish --features spotlight,aeri
cuterfish --remove aeri         <span class="c"># remove again</span>
cuterfish --dry-run --all       <span class="c"># the plan only</span></code></pre>
                <p>The first run saves the installer and the files of your picked features in <code>~/.local/share/cuterfish</code>, and links <code>cuterfish</code> in <code>~/.local/bin</code>. Log out and back in once so the command is on your PATH. If <code>cuterfish</code> is not found, run the saved copy, <code>~/.local/share/cuterfish/install.sh</code> by default.</p>'''

replace_one(old_steps, new_steps)

replace_one(
    'On other systems the same picker downloads and builds only the sources those features need.',
    'On other systems the same walkthrough downloads and builds only the sources those features need.',
)

replace_one(
    '<span><strong>Drop</strong> is part of the installer now: pick <code>drop</code> in the menu or run <code>~/.local/share/cuterfish/install.sh --features drop</code>.',
    '<span><strong>Drop</strong> is part of the installer now: pick <code>drop</code> in the walkthrough or run <code>cuterfish --features drop</code>.',
)

path.write_text(html, encoding="utf-8")
