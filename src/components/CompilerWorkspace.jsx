import { useCallback, useRef, useState } from 'react'
import { CodeEditor } from './CodeEditor'
import { ErrorDisplay } from './ErrorDisplay'
import { ExecutionStatus } from './ExecutionStatus'
import { OutputConsole } from './OutputConsole'
import { StdinPanel } from './StdinPanel'

const POLL_INTERVAL_MS = 800
const EXECUTION_TIMEOUT_MS = 60_000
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
    compilationError: '',
    runtimeError: '',
    executionError: '',
    requestError: '',
    statusDetail: '',
  }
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

function normalizeResult(result) {
  const providerStatus = typeof result.status === 'string' ? result.status : 'Unknown status'
  const output = typeof result.stdout === 'string' ? result.stdout : ''

  if (providerStatus === 'Accepted') {
    return { ...emptyExecution('success'), output, statusDetail: providerStatus }
  }

  if (providerStatus === 'Compilation Error') {
    return {
      ...emptyExecution('compile-error'),
      output,
      compilationError: [result.compileOutput, result.message].filter(Boolean).join('\n')
        || 'The compiler reported an error but returned no diagnostic details.',
      statusDetail: providerStatus,
    }
  }

  if (providerStatus.startsWith('Runtime Error')) {
    return {
      ...emptyExecution('runtime-error'),
      output,
      runtimeError: [result.stderr, result.message].filter(Boolean).join('\n')
        || 'The program failed at runtime but returned no diagnostic details.',
      statusDetail: providerStatus,
    }
  }

  return {
    ...emptyExecution('error'),
    output,
    executionError: [providerStatus, result.compileOutput, result.stderr, result.message]
      .filter(Boolean)
      .join('\n'),
    statusDetail: providerStatus,
  }
}

export function CompilerWorkspace({ theme = 'dark' }) {
  const [language, setLanguage] = useState('cpp')
  const [drafts, setDrafts] = useState(starterCode)
  const [input, setInput] = useState('')
  const [execution, setExecution] = useState(() => emptyExecution())
  const requestInFlight = useRef(false)

  const updateDraft = useCallback((value) => {
    setDrafts((previous) => ({ ...previous, [language]: value ?? '' }))
  }, [language])

  async function handleRun() {
    if (requestInFlight.current) return

    requestInFlight.current = true
    const controller = new AbortController()
    const deadline = Date.now() + EXECUTION_TIMEOUT_MS
    const deadlineTimer = setTimeout(() => controller.abort(), EXECUTION_TIMEOUT_MS)
    setExecution(emptyExecution('running'))

    try {
      const submissionResponse = await fetch('/api/execute', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ language, sourceCode: drafts[language], input }),
        signal: controller.signal,
      })
      const submission = await readApiResponse(submissionResponse)
      if (typeof submission.token !== 'string' || submission.token.length === 0) {
        throw new Error('The execution service did not return a submission token.')
      }

      while (Date.now() < deadline) {
        await new Promise((resolve) => setTimeout(resolve, Math.min(POLL_INTERVAL_MS, deadline - Date.now())))
        if (Date.now() >= deadline) break

        const resultResponse = await fetch(`/api/submissions/${encodeURIComponent(submission.token)}`, {
          signal: controller.signal,
        })
        const result = await readApiResponse(resultResponse)
        if (typeof result.processing !== 'boolean') {
          throw new Error('The execution service returned an invalid processing status.')
        }
        if (result.processing) continue

        setExecution(normalizeResult(result))
        return
      }

      setExecution({
        ...emptyExecution('timeout'),
        executionError: 'The submission did not finish before the 60-second polling deadline.',
      })
    } catch (error) {
      if (controller.signal.aborted) {
        setExecution({
          ...emptyExecution('timeout'),
          executionError: 'The submission did not finish before the 60-second polling deadline.',
        })
      } else {
        const message = error instanceof TypeError
          ? 'Could not reach the execution service. Check the server connection and try again.'
          : error.message || 'The execution request failed.'
        setExecution({ ...emptyExecution('error'), requestError: message })
      }
    } finally {
      clearTimeout(deadlineTimer)
      requestInFlight.current = false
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
          <StdinPanel value={input} onChange={setInput} />
          <OutputConsole output={execution.output} />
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
