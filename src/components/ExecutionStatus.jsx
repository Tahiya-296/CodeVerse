const statusLabels = {
  idle: 'Ready to run.',
  running: 'Running code…',
  success: 'Execution completed.',
  'compile-error': 'Compilation failed.',
  'runtime-error': 'Program stopped with a runtime error.',
  'time-limit': 'Program exceeded the execution time limit.',
  error: 'Execution failed.',
  'request-error': 'Execution request failed.',
  timeout: 'Browser request timed out.',
}

export function ExecutionStatus({ status, detail }) {
  const label = statusLabels[status] ?? statusLabels.error

  return (
    <p id="execution-status" className={`execution-status execution-status--${status}`} role="status" aria-live="polite">
      {status === 'running' && <span className="loading-spinner" aria-hidden="true" />}
      {label}
      {detail && <span className="execution-status-detail"> {detail}</span>}
    </p>
  )
}
