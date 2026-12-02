import assert from 'node:assert/strict'
import { afterEach, test } from 'node:test'
import executeHandler from '../../api/execute.js'
import submissionHandler from '../../api/submissions/[token].js'
import { createSubmission, getSubmission, Judge0Error } from '../services/judge0Service.js'
import { MAX_BODY_BYTES, validateExecuteRequest, isValidSubmissionToken } from '../utils/validation.js'

const originalFetch = globalThis.fetch
const originalEnv = { ...process.env }

afterEach(() => {
  globalThis.fetch = originalFetch
  for (const key of Object.keys(process.env)) {
    if (!(key in originalEnv)) delete process.env[key]
  }
  Object.assign(process.env, originalEnv)
})

function response(status, payload) {
  return { ok: status >= 200 && status < 300, status, json: async () => payload }
}

function mockResponse() {
  return {
    headers: {},
    statusCode: 200,
    setHeader(name, value) { this.headers[name] = value },
    status(code) { this.statusCode = code; return this },
    json(payload) { this.payload = payload; return this },
  }
}

test('request validation accepts the existing frontend contract and defaults stdin', () => {
  assert.deepEqual(validateExecuteRequest({ language: 'cpp', sourceCode: 'int main(){}' }), {
    value: { language: 'cpp', sourceCode: 'int main(){}', input: '' },
  })
})

test('request validation rejects missing source, unknown languages, and oversized input', () => {
  assert.equal(validateExecuteRequest({ language: 'c' }).code, 'SOURCE_REQUIRED')
  assert.equal(validateExecuteRequest({ language: 'python', sourceCode: 'print(1)' }).code, 'INVALID_LANGUAGE')
  assert.equal(validateExecuteRequest({ language: 'c', sourceCode: 'int main(){}', input: 'x'.repeat(65537) }).code, 'INPUT_TOO_LARGE')
})

test('submission token validation rejects malformed tokens', () => {
  assert.equal(isValidSubmissionToken('abc_123-xy'), true)
  assert.equal(isValidSubmissionToken('../other'), false)
  assert.equal(isValidSubmissionToken('x'.repeat(129)), false)
})

test('Judge0 submission uses the configured language ID and stdin', async () => {
  let request
  globalThis.fetch = async (url, options) => {
    request = { url, options }
    return response(201, { token: 'submission_123' })
  }
  const result = await createSubmission({ language: 'cpp', sourceCode: 'int main(){}', input: '42\n' }, {
    JUDGE0_API_URL: 'https://judge.example/api', JUDGE0_API_KEY: 'test-key',
    JUDGE0_API_HOST: 'judge.example', JUDGE0_LANGUAGE_CPP: '54',
  })
  assert.deepEqual(result, { token: 'submission_123' })
  assert.equal(request.url, 'https://judge.example/api/submissions?base64_encoded=false&wait=false')
  assert.equal(request.options.headers['X-RapidAPI-Key'], 'test-key')
  assert.equal(request.options.headers['X-RapidAPI-Host'], 'judge.example')
  assert.deepEqual(JSON.parse(request.options.body), {
    language_id: 54, source_code: 'int main(){}', stdin: '42\n',
    cpu_time_limit: 2, wall_time_limit: 5, memory_limit: 256000,
  })
})

test('C, C++, and Java use their centralized language ID settings', async () => {
  const cases = [
    ['c', 'JUDGE0_LANGUAGE_C', '11'],
    ['cpp', 'JUDGE0_LANGUAGE_CPP', '22'],
    ['java', 'JUDGE0_LANGUAGE_JAVA', '33'],
  ]
  for (const [language, key, id] of cases) {
    let body
    globalThis.fetch = async (_url, options) => {
      body = JSON.parse(options.body)
      return response(201, { token: 'tok' })
    }
    await createSubmission({ language, sourceCode: 'source', input: '' }, {
      JUDGE0_API_URL: 'https://judge.example/api', [key]: id,
    })
    assert.equal(body.language_id, Number(id))
  }
})

test('Judge0 reports processing and completed results without inventing optional fields', async () => {
  globalThis.fetch = async () => response(200, { status: { id: 2, description: 'Processing' } })
  assert.deepEqual(await getSubmission('tok', { JUDGE0_API_URL: 'https://judge.example/api' }), {
    token: 'tok', status: 'Processing', processing: true, stdout: null, stderr: null,
    compileOutput: null, message: null, executionTime: null, memory: null,
  })

  globalThis.fetch = async () => response(200, {
    status: { id: 3, description: 'Accepted' }, stdout: 'hello', time: '0.01', memory: 1234,
  })
  const result = await getSubmission('tok', { JUDGE0_API_URL: 'https://judge.example/api' })
  assert.equal(result.processing, false)
  assert.equal(result.stdout, 'hello')
  assert.equal(result.executionTime, '0.01')
  assert.equal(result.stderr, null)
})

test('missing Judge0 configuration produces a safe setup error', async () => {
  await assert.rejects(createSubmission({ language: 'c', sourceCode: 'x', input: '' }, {}), (error) => {
    assert.ok(error instanceof Judge0Error)
    assert.equal(error.code, 'JUDGE0_NOT_CONFIGURED')
    assert.equal(error.httpStatus, 503)
    return true
  })
})

test('Judge0 network failures are returned as safe service errors', async () => {
  globalThis.fetch = async () => { throw new TypeError('socket details should not leak') }
  await assert.rejects(getSubmission('tok', { JUDGE0_API_URL: 'https://judge.example/api' }), (error) => {
    assert.equal(error.code, 'JUDGE0_UNAVAILABLE')
    assert.equal(error.message, 'Could not connect to Judge0.')
    assert.equal(error.httpStatus, 502)
    return true
  })
})

test('Judge0 authentication and rate-limit responses use safe actionable errors', async () => {
  for (const [status, code, httpStatus] of [
    [401, 'JUDGE0_AUTH_FAILED', 502],
    [403, 'JUDGE0_AUTH_FAILED', 502],
    [429, 'JUDGE0_RATE_LIMITED', 503],
  ]) {
    globalThis.fetch = async () => response(status, { message: 'private provider details' })
    await assert.rejects(getSubmission('valid-token', { JUDGE0_API_URL: 'https://judge.example/api' }), (error) => {
      assert.equal(error.code, code)
      assert.equal(error.httpStatus, httpStatus)
      assert.equal(error.message.includes('private provider details'), false)
      return true
    })
  }
})

test('Judge0 configuration and direct service inputs are validated before network calls', async () => {
  let called = false
  globalThis.fetch = async () => { called = true; return response(201, { token: 'tok' }) }

  await assert.rejects(createSubmission({ language: 'python', sourceCode: 'print(1)', input: '' }, {
    JUDGE0_API_URL: 'https://judge.example/api',
  }), { code: 'INVALID_LANGUAGE', httpStatus: 400 })
  await assert.rejects(createSubmission({ language: 'c', sourceCode: '', input: '' }, {
    JUDGE0_API_URL: 'https://judge.example/api', JUDGE0_LANGUAGE_C: '11',
  }), { code: 'INVALID_SOURCE_CODE', httpStatus: 400 })
  await assert.rejects(getSubmission('../invalid', { JUDGE0_API_URL: 'https://judge.example/api' }), {
    code: 'INVALID_TOKEN', httpStatus: 400,
  })
  await assert.rejects(getSubmission('valid-token', { JUDGE0_API_URL: 'https://user:secret@judge.example/api' }), {
    code: 'JUDGE0_NOT_CONFIGURED', httpStatus: 503,
  })

  assert.equal(called, false)
})

test('Judge0 request timeout is distinguished from a connection failure', async () => {
  globalThis.fetch = async () => {
    const error = new Error('internal timeout detail')
    error.name = 'TimeoutError'
    throw error
  }
  await assert.rejects(getSubmission('valid-token', { JUDGE0_API_URL: 'https://judge.example/api' }), (error) => {
    assert.equal(error.code, 'JUDGE0_TIMEOUT')
    assert.equal(error.httpStatus, 504)
    assert.equal(error.message, 'Judge0 did not respond before the request timed out.')
    return true
  })
})

test('execution endpoint rejects wrong methods and malformed payloads', async () => {
  const methodResponse = mockResponse()
  await executeHandler({ method: 'GET', headers: {} }, methodResponse)
  assert.equal(methodResponse.statusCode, 405)
  assert.equal(methodResponse.headers.Allow, 'POST')

  const typeResponse = mockResponse()
  await executeHandler({ method: 'POST', headers: { 'content-type': 'application/jsonp' }, body: {} }, typeResponse)
  assert.equal(typeResponse.statusCode, 415)

  const lengthResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json', 'content-length': '12bytes' }, body: {},
  }, lengthResponse)
  assert.equal(lengthResponse.statusCode, 400)
  assert.equal(lengthResponse.payload.error.code, 'INVALID_CONTENT_LENGTH')

  const declaredSizeResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: {
      'content-type': 'application/json', 'content-length': String(MAX_BODY_BYTES + 1),
    }, body: { language: 'c', sourceCode: 'int main() {}' },
  }, declaredSizeResponse)
  assert.equal(declaredSizeResponse.statusCode, 413)
  assert.equal(declaredSizeResponse.payload.error.code, 'REQUEST_TOO_LARGE')

  const bodyResponse = mockResponse()
  await executeHandler({ method: 'POST', headers: { 'content-type': 'application/json' }, body: {} }, bodyResponse)
  assert.equal(bodyResponse.statusCode, 400)
  assert.equal(bodyResponse.payload.error.code, 'INVALID_LANGUAGE')

  for (const [body, code] of [
    [[], 'INVALID_REQUEST'],
    [{ language: 'c' }, 'SOURCE_REQUIRED'],
    [{ language: 'python', sourceCode: 'print(1)' }, 'INVALID_LANGUAGE'],
  ]) {
    const validationResponse = mockResponse()
    await executeHandler({
      method: 'POST', headers: { 'content-type': 'application/json' }, body,
    }, validationResponse)
    assert.equal(validationResponse.statusCode, 400)
    assert.equal(validationResponse.payload.error.code, code)
  }

  const sourceResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json' },
    body: { language: 'c', sourceCode: 'x'.repeat(100 * 1024 + 1) },
  }, sourceResponse)
  assert.equal(sourceResponse.statusCode, 413)
  assert.equal(sourceResponse.payload.error.code, 'SOURCE_TOO_LARGE')

  const bodySizeResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json' }, body: { ignored: 'x'.repeat(181 * 1024) },
  }, bodySizeResponse)
  assert.equal(bodySizeResponse.statusCode, 413)
  assert.equal(bodySizeResponse.payload.error.code, 'REQUEST_TOO_LARGE')
})

test('execution endpoint submits the contract fields to Judge0 and returns its token', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  process.env.JUDGE0_LANGUAGE_C = '11'
  let request
  globalThis.fetch = async (url, options) => {
    request = { url, options }
    return response(201, { token: 'c-token_1' })
  }

  const res = mockResponse()
  await executeHandler({
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: { language: 'c', sourceCode: 'int main(void) { return 0; }', input: 'stdin line\n' },
  }, res)

  assert.equal(request.url, 'https://judge.example/api/submissions?base64_encoded=false&wait=false')
  assert.deepEqual(JSON.parse(request.options.body), {
    language_id: 11,
    source_code: 'int main(void) { return 0; }',
    stdin: 'stdin line\n',
    cpu_time_limit: 2,
    wall_time_limit: 5,
    memory_limit: 256000,
  })
  assert.equal(res.statusCode, 202)
  assert.deepEqual(res.payload, { success: true, token: 'c-token_1', status: 'Processing' })
})

test('execution endpoint returns safe Judge0 and configuration errors', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  process.env.JUDGE0_LANGUAGE_CPP = '22'
  globalThis.fetch = async () => response(403, { message: 'secret provider details' })

  const providerResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json' },
    body: { language: 'cpp', sourceCode: 'int main() {}', input: '' },
  }, providerResponse)
  assert.equal(providerResponse.statusCode, 502)
  assert.equal(providerResponse.payload.error.code, 'JUDGE0_AUTH_FAILED')
  assert.equal(JSON.stringify(providerResponse.payload).includes('secret provider details'), false)

  delete process.env.JUDGE0_API_URL
  const configurationResponse = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json' },
    body: { language: 'cpp', sourceCode: 'int main() {}', input: '' },
  }, configurationResponse)
  assert.equal(configurationResponse.statusCode, 503)
  assert.equal(configurationResponse.payload.error.code, 'JUDGE0_NOT_CONFIGURED')
})

test('result endpoint validates the token before calling Judge0', async () => {
  let called = false
  globalThis.fetch = async () => { called = true; return response(200, {}) }
  const res = mockResponse()
  await submissionHandler({ method: 'GET', query: { token: '../bad' } }, res)
  assert.equal(res.statusCode, 400)
  assert.equal(res.payload.error.code, 'INVALID_TOKEN')
  assert.equal(called, false)
})

test('result endpoint returns Judge0 processing state', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  globalThis.fetch = async () => response(200, { status: { id: 1, description: 'In Queue' } })
  const res = mockResponse()
  await submissionHandler({ method: 'GET', query: { token: 'valid-token' } }, res)
  assert.equal(res.statusCode, 200)
  assert.equal(res.headers['Cache-Control'], 'no-store')
  assert.equal(res.payload.processing, true)
  assert.equal(res.payload.status, 'In Queue')
})

test('result endpoint preserves actual accepted output, execution time, and memory', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  let requestedUrl
  globalThis.fetch = async (url) => {
    requestedUrl = url
    return response(200, {
      token: 'accepted-token', status: { id: 3, description: 'Accepted' },
      stdout: '42\n', time: '0.01', memory: 1234,
    })
  }

  const res = mockResponse()
  await submissionHandler({ method: 'GET', query: { token: 'accepted-token' } }, res)
  assert.equal(requestedUrl, 'https://judge.example/api/submissions/accepted-token?base64_encoded=false')
  assert.equal(res.statusCode, 200)
  assert.deepEqual(res.payload, {
    success: true, token: 'accepted-token', status: 'Accepted', processing: false,
    stdout: '42\n', stderr: null, compileOutput: null, message: null,
    executionTime: '0.01', memory: 1234,
  })
})

test('result endpoint preserves compilation and runtime errors as completed Judge0 results', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  const judgeResults = [
    {
      token: 'compile-token', status: { id: 6, description: 'Compilation Error' },
      compile_output: 'main.c:1: error: expected expression',
    },
    {
      token: 'runtime-token', status: { id: 11, description: 'Runtime Error (NZEC)' },
      stderr: 'division by zero', message: 'process exited with code 1', time: '0.02', memory: 2048,
    },
    {
      token: 'tle-token', status: { id: 5, description: 'Time Limit Exceeded' },
      time: '2.00', memory: 4096,
    },
  ]

  for (const judgeResult of judgeResults) {
    globalThis.fetch = async () => response(200, judgeResult)
    const res = mockResponse()
    await submissionHandler({ method: 'GET', query: { token: judgeResult.token } }, res)

    assert.equal(res.statusCode, 200)
    assert.equal(res.payload.success, true)
    assert.equal(res.payload.processing, false)
    assert.equal(res.payload.status, judgeResult.status.description)
    assert.equal(res.payload.compileOutput, judgeResult.compile_output ?? null)
    assert.equal(res.payload.stderr, judgeResult.stderr ?? null)
    assert.equal(res.payload.message, judgeResult.message ?? null)
    assert.equal(res.payload.executionTime, judgeResult.time ?? null)
    assert.equal(res.payload.memory, judgeResult.memory ?? null)
  }
})

test('result endpoint returns a safe not-found response when Judge0 rejects the token', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  globalThis.fetch = async () => response(404, { message: 'private provider details' })
  const res = mockResponse()
  await submissionHandler({ method: 'GET', query: { token: 'unknown-token' } }, res)
  assert.equal(res.statusCode, 404)
  assert.deepEqual(res.payload, {
    success: false, status: 'Error',
    error: { code: 'INVALID_TOKEN', message: 'Submission was not found.' },
  })
})

const validPrograms = {
  c: '#include <stdio.h>\nint main(void) { int value; if (scanf("%d", &value) != 1) return 0; printf("%d\\n", value); return 0; }',
  cpp: '#include <iostream>\nint main() { int value; std::cin >> value; std::cout << value << "\\n"; }',
  java: 'import java.util.Scanner; public class Main { public static void main(String[] args) { Scanner scanner = new Scanner(System.in); System.out.println(scanner.nextLine()); } }',
}

const invalidPrograms = {
  c: 'int main(void) { return missing_symbol; }',
  cpp: 'int main() { missing_symbol; }',
  java: 'public class Main { public static void main(String[] args) { int value = ; } }',
}

test('mocked end-to-end lifecycle submits C, C++, and Java with stdin and returns output', async () => {
  const cases = [
    ['c', 'JUDGE0_LANGUAGE_C', '11'],
    ['cpp', 'JUDGE0_LANGUAGE_CPP', '22'],
    ['java', 'JUDGE0_LANGUAGE_JAVA', '33'],
  ]

  for (const [language, languageKey, languageId] of cases) {
    process.env.JUDGE0_API_URL = 'https://judge.example/api'
    process.env[languageKey] = languageId
    let submittedBody
    globalThis.fetch = async (url, options) => {
      if (options.method === 'POST') {
        submittedBody = JSON.parse(options.body)
        return response(201, { token: `${language}-lifecycle-token` })
      }
      assert.equal(url, `https://judge.example/api/submissions/${language}-lifecycle-token?base64_encoded=false`)
      return response(200, {
        token: `${language}-lifecycle-token`, status: { id: 3, description: 'Accepted' },
        stdout: `${language} received: 42\n`, time: '0.01', memory: 1024,
      })
    }

    const executeResponse = mockResponse()
    await executeHandler({
      method: 'POST', headers: { 'content-type': 'application/json' },
      body: { language, sourceCode: validPrograms[language], input: '42\n' },
    }, executeResponse)
    assert.equal(executeResponse.statusCode, 202)
    assert.equal(executeResponse.payload.token, `${language}-lifecycle-token`)
    assert.equal(submittedBody.language_id, Number(languageId))
    assert.equal(submittedBody.stdin, '42\n')

    const resultResponse = mockResponse()
    await submissionHandler({ method: 'GET', query: { token: executeResponse.payload.token } }, resultResponse)
    assert.equal(resultResponse.statusCode, 200)
    assert.equal(resultResponse.payload.processing, false)
    assert.equal(resultResponse.payload.status, 'Accepted')
    assert.equal(resultResponse.payload.stdout, `${language} received: 42\n`)
  }
})

test('mocked lifecycle preserves compilation failures for each supported language', async () => {
  const cases = [
    ['c', 'JUDGE0_LANGUAGE_C', '11'],
    ['cpp', 'JUDGE0_LANGUAGE_CPP', '22'],
    ['java', 'JUDGE0_LANGUAGE_JAVA', '33'],
  ]

  for (const [language, languageKey, languageId] of cases) {
    process.env.JUDGE0_API_URL = 'https://judge.example/api'
    process.env[languageKey] = languageId
    globalThis.fetch = async (_url, options) => options.method === 'POST'
      ? response(201, { token: `${language}-compile-token` })
      : response(200, {
        token: `${language}-compile-token`, status: { id: 6, description: 'Compilation Error' },
        compile_output: `${language}: mocked compiler diagnostic`,
      })

    const executeResponse = mockResponse()
    await executeHandler({
      method: 'POST', headers: { 'content-type': 'application/json' },
      body: { language, sourceCode: invalidPrograms[language], input: '' },
    }, executeResponse)
    assert.equal(executeResponse.statusCode, 202)

    const resultResponse = mockResponse()
    await submissionHandler({ method: 'GET', query: { token: executeResponse.payload.token } }, resultResponse)
    assert.equal(resultResponse.payload.success, true)
    assert.equal(resultResponse.payload.processing, false)
    assert.equal(resultResponse.payload.status, 'Compilation Error')
    assert.equal(resultResponse.payload.compileOutput, `${language}: mocked compiler diagnostic`)
  }
})

test('execution endpoint reports safe Judge0 connection failures', async () => {
  process.env.JUDGE0_API_URL = 'https://judge.example/api'
  process.env.JUDGE0_LANGUAGE_C = '11'
  globalThis.fetch = async () => { throw new TypeError('private network details') }

  const res = mockResponse()
  await executeHandler({
    method: 'POST', headers: { 'content-type': 'application/json' },
    body: { language: 'c', sourceCode: 'int main(void) { return 0; }', input: '' },
  }, res)

  assert.equal(res.statusCode, 502)
  assert.deepEqual(res.payload, {
    success: false, status: 'Error',
    error: { code: 'JUDGE0_UNAVAILABLE', message: 'Could not connect to Judge0.' },
  })
  assert.equal(JSON.stringify(res.payload).includes('private network details'), false)
})
