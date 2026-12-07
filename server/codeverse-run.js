import { execFile } from 'node:child_process'
import { MAX_BODY_BYTES, validateExecuteRequest } from '../member-2/utils/validation.js'

const RUN_TIMEOUT_MS = 3_000
const MAX_CAPTURE_BYTES = 64 * 1024

function sendJson(response, status, payload) {
  response.writeHead(status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Cache-Control': 'no-store',
  })
  response.end(JSON.stringify(payload))
}

function sendError(response, status, message) {
  sendJson(response, status, { success: false, error: { message } })
}

async function readBody(request) {
  const chunks = []
  let size = 0

  for await (const chunk of request.iterator({ destroyOnReturn: false })) {
    size += chunk.length
    if (size > MAX_BODY_BYTES) {
      request.resume()
      return null
    }
    chunks.push(chunk)
  }

  return Buffer.concat(chunks).toString('utf8')
}

async function handleRun(request, response, runnerPath) {
  if (request.method !== 'POST') {
    response.setHeader('Allow', 'POST')
    return sendError(response, 405, 'Use POST to run code.')
  }

  const mediaType = request.headers['content-type']?.split(';', 1)[0].trim().toLowerCase()
  if (mediaType !== 'application/json') {
    return sendError(response, 415, 'Send the request as application/json.')
  }

  if (Number(request.headers['content-length']) > MAX_BODY_BYTES) {
    request.resume()
    return sendError(response, 413, 'Request body exceeds the allowed size.')
  }

  let payload
  try {
    if ('body' in request) {
      // Vercel provides a JSON body getter on the Node.js request.
      payload = request.body
      if (Buffer.byteLength(JSON.stringify(payload) ?? '', 'utf8') > MAX_BODY_BYTES) {
        return sendError(response, 413, 'Request body exceeds the allowed size.')
      }
    } else {
      const body = await readBody(request)
      if (body === null) return sendError(response, 413, 'Request body exceeds the allowed size.')
      payload = JSON.parse(body)
    }
  } catch {
    return sendError(response, 400, 'Request body must contain valid JSON.')
  }

  const validation = validateExecuteRequest(payload)
  if (validation.code) {
    const status = ['SOURCE_TOO_LARGE', 'INPUT_TOO_LARGE'].includes(validation.code) ? 413 : 400
    return sendError(response, status, validation.message)
  }

  const { language, sourceCode, input } = validation.value
  if (input !== '') return sendError(response, 400, 'The local demo supports source code only. Leave Standard Input empty.')
  if (!runnerPath) return sendError(response, 503, 'Set CODEVERSE_RUNNER_PATH to the CodeVerse executable.')

  const { error, stdout, stderr } = await executeRunner(runnerPath, language, sourceCode, response)
  if (response.destroyed) return

  if (error?.code === 'ERR_CHILD_PROCESS_STDIO_MAXBUFFER') {
    return sendError(response, 502, 'The CodeVerse runner exceeded the output limit.')
  }
  if (error?.killed) return sendError(response, 504, 'The CodeVerse runner timed out.')
  if (error?.code === 'ENOENT') {
    return sendError(response, 503, 'The CodeVerse executable was not found.')
  }

  const status = !error ? 'success'
    : error.code === 1 ? 'compile-error'
    : error.code === 2 ? 'runtime-error'
    : null

  if (!status) return sendError(response, 502, 'Could not run the CodeVerse executable.')
  sendJson(response, 200, { success: true, status, stdout, stderr })
}

function executeRunner(runnerPath, language, sourceCode, response) {
  return new Promise((resolve) => {
    const child = execFile(runnerPath, [language], {
      shell: false,
      windowsHide: true,
      timeout: RUN_TIMEOUT_MS,
      maxBuffer: MAX_CAPTURE_BYTES,
      encoding: 'utf8',
    }, (error, stdout, stderr) => {
      response.off('close', onClose)
      resolve({ error, stdout, stderr })
    })

    function onClose() {
      if (!response.writableFinished) child.kill()
    }

    response.once('close', onClose)
    // The process callback reports failures when a runner closes its input early.
    child.stdin?.on('error', () => {})
    child.stdin?.end(sourceCode)
  })
}

export function createCodeVerseRunHandler(runnerPath) {
  return async (request, response) => {
    try {
      await handleRun(request, response, runnerPath)
    } catch {
      if (!response.destroyed && !response.headersSent) {
        sendError(response, 500, 'Could not process the CodeVerse execution request.')
      }
    }
  }
}
