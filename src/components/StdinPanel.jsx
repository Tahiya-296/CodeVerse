export function StdinPanel({ value, onChange, disabled = false }) {
  return (
    <section className="workspace-panel stdin-panel" aria-labelledby="stdin-title">
      <label className="workspace-panel-title" id="stdin-title" htmlFor="standard-input">
        Standard Input <span className="panel-hint">stdin</span>
      </label>
      <textarea
        id="standard-input"
        value={value}
        onChange={(event) => onChange(event.target.value)}
        rows={4}
        disabled={disabled}
        spellCheck={false}
        placeholder="Type input your program should read…"
        aria-describedby="stdin-help"
      />
      <p className="panel-help" id="stdin-help">{disabled ? 'Standard Input is unavailable in the local demo.' : 'Input is sent to your program when you select Run.'}</p>
    </section>
  )
}
