export function ErrorDisplay({ compilationError, runtimeError, executionError, requestError }) {
  return (
    <section className="workspace-panel error-panel" aria-labelledby="error-title">
      <h2 className="workspace-panel-title" id="error-title">Errors</h2>
      <div className="error-result" aria-live="polite">
        <h3>Compilation</h3>
        {compilationError
          ? <pre>{compilationError}</pre>
          : <p className="empty-result">No compilation errors.</p>}
      </div>
      <div className="error-result" aria-live="polite">
        <h3>Runtime</h3>
        {runtimeError
          ? <pre>{runtimeError}</pre>
          : <p className="empty-result">No runtime errors.</p>}
      </div>
      {executionError && (
        <div className="error-result" aria-live="polite">
          <h3>Execution</h3>
          <pre>{executionError}</pre>
        </div>
      )}
      {requestError && (
        <div className="error-result request-error" role="alert">
          <h3>Request</h3>
          <pre>{requestError}</pre>
        </div>
      )}
    </section>
  )
}
