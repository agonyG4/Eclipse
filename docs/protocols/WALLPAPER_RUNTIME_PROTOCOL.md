# Wallpaper Runtime Protocol Qualification

Paper wallpaper control actions are served by the `WallpaperControlServer` hosted
inside the running `astrea-shell` process. `astrea-settings` is a client of the
Shell-owned socket; rebuilding Settings alone does not update the live Paper
endpoint.

## Safe action qualification

Send a well-formed removal request for an intentionally unknown managed ID:

```bash
printf 'wallpaper remove {"id":"astrea://wallpaper/user/0000000000000000000000000000000000000000000000000000000000000000"}\n' \
  | socat - UNIX-CONNECT:"$XDG_RUNTIME_DIR/astrea-shell/wallpaper.sock"
```

A secondary Typhon session (started while another one is running) exports
`ASTREA_SESSION_INSTANCE`, and its Shell listens on
`wallpaper-$ASTREA_SESSION_INSTANCE.sock` instead.

On a Shell with wallpaper removal support, the expected response is a normal
known-action error such as `wallpaper-not-found`. If the response contains
`Unknown Paper wallpaper action`, the active Shell server is older than the
Settings client.

After installing an updated Shell binary, restart the user service so the live
endpoint is replaced:

```bash
systemctl --user restart astrea-shell.service
```

Restarting Settings alone does not update the Paper endpoint. To record which
binary owns the running service, find its PID and inspect:

```bash
pid="$(systemctl --user show --property MainPID --value astrea-shell.service)"
readlink -f "/proc/$pid/exe"
```

## Optional animated wallpaper control

Settings > Wallpaper > Animated Wallpapers uses the supported
`waywallen-switch --json` client asynchronously. Static Paper remains
independent. Install the client on PATH, or set
`ASTREA_WAYWALLEN_SWITCH` to its absolute executable path. For a running
same-user AppImage daemon, Settings discovers the sibling client from its
process executable. Start the engine without its external UI or layer shell:

```bash
waywallen --no-ui --no-display --no-tray
```

Refresh obtains native display IDs and up to 100 matching library entries.
Apply targets an explicit native display; Stop all / Start all are deliberately
global because the published CLI has no per-display stop. No renderer is
linked to Settings, and opening the static wallpaper page does not spawn
the daemon. Renderer-specific properties and FPS/resolution editing are
not exposed by this initial integration.
