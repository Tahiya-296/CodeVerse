import { useCallback, useEffect, useRef, useState } from 'react'
import { CodeEditor } from './CodeEditor'
import { ErrorDisplay } from './ErrorDisplay'
import { ExecutionStatus } from './ExecutionStatus'
import { OutputConsole } from './OutputConsole'
import { StdinPanel } from './StdinPanel'

const POLL_INTERVAL_MS = 1000
const EXECUTION_TIMEOUT_MS = 60_000
const localDemo = import.meta.env.MODE === 'vercel' || import.meta.env.MODE === 'render'
  || (import.meta.env.DEV && import.meta.env.VITE_CODEVERSE_LOCAL_DEMO === '1')
const demoStarter = 'int x = 2; x = x + 3; print(x);\n'
const starterCode = {
  c: `#include <stdio.h>

int main(void) {
    printf("Hello, CodeVerse!\\n");
    return 0;
}
`,
  cpp: `#include <iostream>

int main() {
    std::cout << "Hello, CodeVerse!" << '\\n';
    return 0;
}
`,
  java: `public class Main {
    public static void main(String[] args) {
        System.out.println("Hello, CodeVerse!");
    }
}
`,
}

function emptyExecution(status = 'idle') {
  return {
    status,
    output: '',
    programDiagnostics: '',
    compilationError: '',
    runtimeError: '',
    executionError: '',
    requestError: '',
    statusDetail: '',
  }
}

function waitForPoll(signal) {
  return new Promise((resolve) => {
    if (signal.aborted) {
      resolve()
      return
    }

    const timer = setTimeout(finish, POLL_INTERVAL_MS)
    signal.addEventListener('abort', finish)

    function finish() {
      clearTimeout(timer)
      signal.removeEventListener('abort', finish)
      resolve()
    }
  })
}

async function readApiResponse(response) {
  let payload
  try {
    payload = await response.json()
  } catch {
    throw new Error(`The execution service returned an invalid response (HTTP ${response.status}).`)
  }

  if (!response.ok || payload?.success !== true) {
    const code = payload?.error?.code
    const message = payload?.error?.message || `The execution request failed (HTTP ${response.status}).`
    throw new Error(code ? `${code}: ${message}` : message)
  }

  return payload
}

function joinDiagnostics(...values) {
  return values.filter((value) => typeof value === 'string' && value.length > 0).join('\n')
}

function normalizeResult(result) {
  const providerStatus = typeof result.status === 'string' ? result.status : 'Unknown status'
  const status = providerStatus.trim().toLowerCase()
  const diagnostics = joinDiagnostics(result.stderr, result.message)
  const execution = {
    ...emptyExecution(),
    output: typeof result.stdout === 'string' ? result.stdout : '',
    compilationError: joinDiagnostics(result.compileOutput),
    statusDetail: providerStatus,
  }

  if (status === 'accepted') {
    return { ...execution, status: 'success', programDiagnostics: diagnostics }
  }

  if (status === 'compilation error') {
    return {
      ...execution,
      status: 'compile-error',
      compilationError: joinDiagnostics(execution.compilationError, diagnostics),
    }
  }

  if (status.startsWith('runtime error')) {
    return { ...execution, status: 'runtime-error', runtimeError: diagnostics }
  }

  if (status === 'time limit exceeded') {
    return { ...execution, status: 'time-limit', executionError: diagnostics }
  }

  return { ...execution, status: 'error', executionError: diagnostics }
}

export function CompilerWorkspace({ theme = 'dark' }) {
  const [language, setLanguage] = useState('cpp')
  const [drafts, setDrafts] = useState(localDemo ? { c: demoStarter, cpp: demoStarter, java: demoStarter } : starterCode)
  const [input, setInput] = useState('')
  const [execution, setExecution] = useState(() => emptyExecution())
  const requestInFlight = useRef(null)

  useEffect(() => {
    return () => {
      const controller = requestInFlight.current
      requestInFlight.current = null
      controller?.abort()
    }
  }, [])

  const updateDraft = useCallback((value) => {
    setDrafts((previous) => ({ ...previous, [language]: value ?? '' }))
  }, [language])

  async function handleRun() {
    if (requestInFlight.current) return

    const controller = new AbortController()
    const { signal } = controller
    requestInFlight.current = controller
    const deadlineTimer = setTimeout(() => controller.abort(), EXECUTION_TIMEOUT_MS)
    setExecution(emptyExecution('running'))

    try {
      if (localDemo) {
        const response = await fetch('/api/codeverse-run', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ language, sourceCode: drafts[language], input }),
          signal,
        })
        const { status, stdout, stderr } = await readApiResponse(response)
        signal.throwIfAborted()
        setExecution({
          ...emptyExecution(status),
          output: stdout,
          compilationError: status === 'compile-error' ? stderr : '',
          runtimeError: status === 'runtime-error' ? stderr : '',
          programDiagnostics: status === 'success' ? stderr : '',
          statusDetail: 'CodeVerse local compiler',
        })
        return
      }

      const submissionResponse = await fetch('/api/execute', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ language, sourceCode: drafts[language], input }),
        signal,
      })
      const submission = await readApiResponse(submissionResponse)
      signal.throwIfAborted()
      if (typeof submission.token !== 'string' || submission.token.length === 0) {
        throw new Error('The execution service did not return a submission token.')
      }

      while (true) {
        await waitForPoll(signal)
        signal.throwIfAborted()

        const resultResponse = await fetch(`/api/submissions/${encodeURIComponent(submission.token)}`, {
          signal,
        })
        const result = await readApiResponse(resultResponse)
        signal.throwIfAborted()
        if (typeof result.processing !== 'boolean') {
          throw new Error('The execution service returned an invalid processing status.')
        }
        if (result.processing) continue

        setExecution(normalizeResult(result))
        return
      }
    } catch (error) {
      if (requestInFlight.current !== controller) return

      if (signal.aborted) {
        setExecution({
          ...emptyExecution('timeout'),
          requestError: 'Waiting for the submission or its result exceeded the 60-second browser deadline.',
        })
      } else {
        const message = error instanceof TypeError
          ? 'Could not reach the execution service. Check the server connection and try again.'
          : error instanceof Error ? error.message : 'The execution request failed.'
        setExecution({ ...emptyExecution('request-error'), requestError: message })
      }
    } finally {
      clearTimeout(deadlineTimer)
      if (requestInFlight.current === controller) requestInFlight.current = null
    }
  }

  return (
    <section className="workspace" aria-label="Compiler workspace">
      <div className="workspace-toolbar">
        <button
          className="run-button"
          type="button"
          onClick={handleRun}
          disabled={execution.status === 'running'}
          aria-describedby="execution-status"
        >
          {execution.status === 'running' ? 'Running…' : 'Run'}
        </button>
        <ExecutionStatus status={execution.status} detail={execution.statusDetail} />
      </div>

      <div className="workspace-grid">
        <CodeEditor
          language={language}
          sourceCode={drafts[language]}
          onLanguageChange={setLanguage}
          onSourceCodeChange={updateDraft}
          theme={theme}
        />

        <div className="workspace-panels">
          <StdinPanel value={input} onChange={setInput} disabled={localDemo} />
          <OutputConsole output={execution.output} programDiagnostics={execution.programDiagnostics} />
          <ErrorDisplay
            compilationError={execution.compilationError}
            runtimeError={execution.runtimeError}
            executionError={execution.executionError}
            requestError={execution.requestError}
          />
        </div>
      </div>
    </section>
  )
}
