import { useCallback, useState } from 'react'
import { CodeEditor } from './CodeEditor'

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

const POLL_INTERVAL_MS = 1000
const MAX_POLL_ATTEMPTS = 30
const emptyExecution = {
  status: 'idle',
  statusMessage: 'Execution service not connected.',
  output: '',
  compilationError: '',
  runtimeError: '',
}

function wait(milliseconds) {
  return new Promise((resolve) => setTimeout(resolve, milliseconds))
}

async function readJson(response) {
  try {
    return await response.json()
  } catch {
    throw new Error('The execution service returned an invalid response.')
  }
}

export function CompilerWorkspace() {
  const [language, setLanguage] = useState('cpp')
  const [drafts, setDrafts] = useState(starterCode)
  const [input, setInput] = useState('')
  const [execution, setExecution] = useState(emptyExecution)

  const updateDraft = useCallback((value) => {
    setDrafts((previous) => ({ ...previous, [language]: value ?? '' }))
  }, [language])

  async function handleRun() {
    setExecution({ ...emptyExecution, status: 'running', statusMessage: 'Submitting code…' })

    try {
      const submissionResponse = await fetch('/api/execute', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ language, sourceCode: drafts[language], input }),
      })
      const submission = await readJson(submissionResponse)
      if (!submissionResponse.ok || !submission.success || !submission.token) {
        throw new Error(submission.error?.message || 'Could not submit code for execution.')
      }

      let result
      for (let attempt = 0; attempt < MAX_POLL_ATTEMPTS; attempt += 1) {
        await wait(POLL_INTERVAL_MS)
        const resultResponse = await fetch(`/api/submissions/${encodeURIComponent(submission.token)}`)
        result = await readJson(resultResponse)
        if (!resultResponse.ok || !result.success) {
          throw new Error(result.error?.message || 'Could not retrieve the execution result.')
        }
        if (!result.processing) break
      }

      if (!result || result.processing) {
        throw new Error('Execution is taking longer than expected. Please try again.')
      }

      const compilationError = result.compileOutput || ''
      const runtimeError = [result.stderr, result.message].filter(Boolean).join('\n')
      const statusName = (result.status || '').toLowerCase()
      let status = 'error'
      let statusMessage = result.status || 'Execution finished with an unknown status.'

      if (statusName === 'accepted') {
        status = 'success'
        statusMessage = 'Execution completed.'
      } else if (statusName.includes('compilation error') || compilationError) {
        status = 'compile-error'
        statusMessage = 'Compilation failed.'
      } else if (statusName.includes('runtime error') || statusName.includes('time limit') || runtimeError) {
        status = 'runtime-error'
        statusMessage = result.status || 'Program stopped with a runtime error.'
      }

      setExecution({
        status,
        statusMessage,
        output: result.stdout || '',
        compilationError,
        runtimeError,
      })
    } catch (error) {
      setExecution({
        ...emptyExecution,
        status: 'error',
        statusMessage: error instanceof Error ? error.message : 'Execution could not be completed.',
      })
    }
  }

  return (
    <section className="workspace" aria-label="Compiler workspace">
      <div className="workspace-toolbar">
        <button className="run-button" type="button" onClick={handleRun} aria-describedby="execution-status" disabled={execution.status === 'running'}>
          {execution.status === 'running' ? 'Running…' : 'Run'}
        </button>
        <p id="execution-status" role="status">
          {execution.statusMessage}
        </p>
      </div>

      <div className="workspace-grid">
        <CodeEditor
          language={language}
          sourceCode={drafts[language]}
          onLanguageChange={setLanguage}
          onSourceCodeChange={updateDraft}
        />

        <div className="workspace-panels">
          <div className="workspace-panel">
            <label className="workspace-panel-title" htmlFor="standard-input">Standard Input</label>
            <textarea
              id="standard-input"
              value={input}
              onChange={(event) => setInput(event.target.value)}
              rows={3}
              spellCheck={false}
            />
          </div>

          <section className="workspace-panel" aria-labelledby="output-title">
            <h2 className="workspace-panel-title" id="output-title">Output</h2>
            {execution.output ? <pre>{execution.output}</pre> : <p>No output yet.</p>}
          </section>

          <section className="workspace-panel" aria-labelledby="error-title">
            <h2 className="workspace-panel-title" id="error-title">Error</h2>
            {execution.compilationError || execution.runtimeError
              ? <pre>{[execution.compilationError, execution.runtimeError].filter(Boolean).join('\n')}</pre>
              : <p>No error results yet.</p>}
          </section>
        </div>
      </div>
    </section>
  )
}
