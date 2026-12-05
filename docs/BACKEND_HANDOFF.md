# CodeVerse Backend Handoff

## 1. Project Overview

CodeVerse is a browser-based workspace for writing C, C++, and Java. Its intended online compiler workflow takes the selected language, source code, and optional standard input, then displays program output or diagnostics. React and Monaco provide the editor and workspace. Member 2's branch implements the server-side bridge to Judge0 through two Vercel-style API handlers. Judge0 is responsible for compilation and execution.

This handoff describes the following committed snapshots. The combined frontend and a live deployment are pending verification.

| Branch | Inspected commit |
| --- | --- |
| `main` | `763ee4ae3a5031a5ed7797c9989a36fd0b18a709` |
| `member-2/backend-compiler-integration` | `00eb401a131e46cb0de9b985430e6ce5c3b04ce3` |
| `member-3` | `936ce016b266e02de42fbf4841bf5b0ebe7e8e4e` |

## 2. Current Main Branch Status

- **Frontend.** React renders the JSX workspace, Vite supplies the development server and builds the static frontend, and Monaco provides editing, syntax highlighting, search, word wrap, and cursor position.
- **Language and drafts.** The selector offers C (`c`), C++ (`cpp`), and Java (`java`). C++ is selected initially. `CompilerWorkspace.jsx` owns the selected language and a separate draft for each language. Switching languages keeps edits in memory while the page is open.
- **Standard Input.** A controlled multiline textarea stores stdin in workspace state. Reloading restores the starter drafts and clears stdin.
- **Run.** The button is a placeholder. The workspace initially says “Execution service not connected.” Clicking Run adds “No code was run.” The click updates local state only.
- **Results and layout.** Output and Error show “No output yet.” and “No error results yet.” The editor and result panels sit side by side on wider screens and stack on narrow screens.
- **Current limits.** The committed tree has no API routes, browser API calls, or server-side environment configuration. C, C++, and Java are available for editing.

Sources: [main workspace](https://github.com/Tahiya-296/CodeVerse/blob/763ee4ae3a5031a5ed7797c9989a36fd0b18a709/src/components/CompilerWorkspace.jsx), [main README](https://github.com/Tahiya-296/CodeVerse/blob/763ee4ae3a5031a5ed7797c9989a36fd0b18a709/README.md)

## 3. Team Responsibilities

| Member | Work evidenced by Git |
| --- | --- |
| Member 1 | The frontend baseline is on `main`. Its history records the React/Vite setup, Monaco editor, workspace panels, migration from TypeScript to JSX, and frontend documentation. The earlier `feature/code-editor` tip (`9915df4`) is already in `main`'s history. Git shows this work under Tahiya-296. |
| Member 2 | Commit `00eb401` by `shakirasultana200-rgb` implements submission and result handlers, validation, Judge0 integration, environment-based language mapping, mocked tests, and a Run flow that uses the API. The branch also contains backend setup and contract documents. |
| Member 3 | Commits `794828e`, `1aa396d`, and `936ce01` by `tahsintanha-blip` implement the UI foundation, responsive and accessibility changes, and theme contrast improvements. Member 3's result components are ready to accept display data. Their Run button remains a placeholder. |

## 4. Member 2 Backend API Contract

### POST /api/execute

Send an `application/json` object with these fields.

| Field | Requirement |
| --- | --- |
| `language` | Required string. Allowed values are `c`, `cpp`, and `java`. |
| `sourceCode` | Required string containing at least one non-whitespace character, up to 100 KiB measured in UTF-8. The original string is forwarded to Judge0. |
| `input` | Optional string for stdin, up to 64 KiB measured in UTF-8. Omission defaults to the empty string. |

The handler rejects a declared `Content-Length` above 180 KiB and also validates the source and stdin limits individually. After Judge0 returns a valid token, the handler sends HTTP `202 Accepted`.

```json
{
  "success": true,
  "token": "<submission-token>",
  "status": "Processing"
}
```

The token identifies the queued submission. Retrieve its result with the GET route below.

### GET /api/submissions/:token

Use the token returned by POST. The handler accepts tokens of 1–128 letters, digits, underscores, or hyphens. A successful lookup returns HTTP `200` with these fields.

| Field | Behavior |
| --- | --- |
| `success` | `true` when the lookup succeeded. |
| `token` | The token from the request. |
| `status` | Judge0's status description, or `"Unknown"` if the description is missing or is not a string. |
| `processing` | `true` for Judge0 status IDs `1` and `2`. `false` for other numeric status IDs. |
| `stdout`, `stderr` | Program output and standard error from Judge0. |
| `compileOutput` | Judge0's `compile_output` field. |
| `message` | Judge0's message. |
| `executionTime`, `memory` | Judge0's `time` and `memory` values, passed through without conversion. |

The handler returns `null` for absent output, diagnostics, message, time, and memory values. Poll while `processing` is `true` and stop when it is `false`. The GET response can carry a description such as `"In Queue"` while processing. A completed result can also carry a compilation or runtime failure with HTTP `200`, so check the returned status and diagnostics.

### Error responses

Both handlers return handled errors in this shape.

```json
{
  "success": false,
  "status": "Error",
  "error": {
    "code": "INVALID_LANGUAGE",
    "message": "Unsupported programming language."
  }
}
```

| HTTP status | Implemented codes |
| --- | --- |
| `400` | `INVALID_REQUEST`, `INVALID_LANGUAGE`, `SOURCE_REQUIRED`, or malformed `INVALID_TOKEN` |
| `404` | `INVALID_TOKEN` when Judge0 reports that the submission was not found |
| `405` | `METHOD_NOT_ALLOWED`, with an `Allow` header |
| `413` | `REQUEST_TOO_LARGE`, `SOURCE_TOO_LARGE`, or `INPUT_TOO_LARGE` |
| `415` | `INVALID_CONTENT_TYPE` |
| `502` | `JUDGE0_UNAVAILABLE` or `JUDGE0_INVALID_RESPONSE` |
| `503` | `JUDGE0_NOT_CONFIGURED` |
| `504` | `JUDGE0_TIMEOUT` |

Sources: [submission handler](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/api/execute.js), [result handler](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/api/submissions/%5Btoken%5D.js), [branch API contract](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/member-2/docs/API_CONTRACT.md)

## 5. Judge0 Integration

The server posts JSON to Judge0's `/submissions?base64_encoded=false&wait=false`, mapping `language` to `language_id`, `sourceCode` to `source_code`, and `input` to `stdin`. It returns the token to the browser. The browser polls CodeVerse's result route, which queries Judge0 at `/submissions/{token}?base64_encoded=false`. Each poll retrieves the original submission.

| Server-side variable | Requirement |
| --- | --- |
| `JUDGE0_API_URL` | Required base URL, including any provider-specific API path. The code requires HTTPS and allows HTTP for `localhost` and `127.0.0.1`. |
| `JUDGE0_LANGUAGE_C`, `JUDGE0_LANGUAGE_CPP`, `JUDGE0_LANGUAGE_JAVA` | Each is required to run its corresponding language. Use the positive integer ID reported by the selected Judge0 instance. |
| `JUDGE0_API_KEY` | Optional. Sent as `X-RapidAPI-Key` when set. |
| `JUDGE0_API_HOST` | Optional. Sent as `X-RapidAPI-Host` when set. |

The service requests `cpu_time_limit: 2` seconds, `wall_time_limit: 5` seconds, and `memory_limit: 256000` in Judge0's request units. Each upstream HTTP request has an 8-second timeout. The branch's client waits roughly 800 ms before each poll and starts polls within a 60-second window after submission, with an in-flight request able to finish after that window.

The actual endpoint and authentication requirements, compiler versions behind the configured IDs, and the effective limits remain unverified. The branch contains Node tests with mocked Judge0 responses. The handoff inspection read the tests without running them or contacting a live Judge0 service.

Sources: [Judge0 service](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/member-2/services/judge0Service.js), [environment template](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/.env.example)

## 6. Member 3 UI Implementation

| Component | Committed behavior |
| --- | --- |
| `StdinPanel` | Controlled multiline input with a label and help text. |
| `OutputConsole` | A stdout heading and a preformatted output area with an empty state. |
| `ErrorDisplay` | Separate Compilation and Runtime sections, each with an empty state and a polite live region. |
| `ExecutionStatus` | An accessible live status with labels for `idle`, `running`, `success`, `compile-error`, `runtime-error`, `unavailable`, and `error`. The running state has a spinner. |

Unlike the inline panels on `main`, Member 3's workspace uses the components above. The branch also adds a light/dark theme toggle persisted in local storage, matching Monaco themes, and responsive styling. The workspace initializes in `idle`, and clicking Run only sets `unavailable` with empty results. The other status labels are implemented display states that the Run flow does not reach.

Source: [Member 3 workspace and component directory](https://github.com/Tahiya-296/CodeVerse/tree/936ce016b266e02de42fbf4841bf5b0ebe7e8e4e/src/components)

## 7. Integration Conflicts

Both member branches edit `src/components/CompilerWorkspace.jsx` from different points in `main`'s history. Reconcile the overlapping edits and review Member 3's CSS against the narrow-screen fixes on current `main`.

| Area | Current `main` | Member 2 | Member 3 |
| --- | --- | --- | --- |
| Language and drafts | Workspace owns both and passes controlled props to `CodeEditor`. | Keeps the workspace-owned state and uses it to construct the POST body. | `CodeEditor` owns both internally. The workspace receives neither value. |
| Run | Sets `hasAttemptedRun`. | Submits, polls, and disables Run while processing. | Sets `unavailable` and clears the display fields. |
| Results | Inline empty Output and Error panels. | Stores `output` and one `error` string that joins `compileOutput`, `stderr`, and `message`. | Renders `output`, `compilationError`, and `runtimeError` as distinct fields. |
| Status | Placeholder text controlled by a Boolean. | Uses local `idle`, `processing`, `timeout`, and `error` states and displays the returned Judge0 description on completion. | Expects the status keys in Section 6. Unrecognized values use the generic error label. |

Taking Member 3's workspace as-is leaves the Run handler without the selected draft. Taking Member 2's workspace as-is drops Member 3's result components. Passing Judge0 status descriptions directly to `ExecutionStatus` would also send values such as `Accepted` to its generic error label. Resolve state ownership and define the status and diagnostic mapping before merging the combined work into `main`.

## 8. Recommended Integration Sequence

1. Start a dedicated integration branch from current `main` when integration is authorized. Review each feature branch against its own merge base so later fixes on `main` remain visible during conflict resolution.
2. Bring in Member 2's API handlers, Judge0 service, validation and language mapping, environment template, and backend tests. Review the existing test script addition as part of that work.
3. Bring in Member 3's themed editor, panel components, and responsive styles. Keep language, drafts, and stdin accessible to the workspace so Run can submit the active draft. Keep the editor's theme support and controlled editing props together.
4. Wire Run to submit once and poll using the returned token. Translate pending, accepted, compilation failure, runtime failure, timeout, and API failure into suitable UI states. Put `stdout` in Output and `compileOutput` in Compilation. Route `stderr` and `message` according to the result status so service errors and runtime diagnostics remain distinguishable. Include clear feedback for timeouts.
5. Run the mocked backend tests, then check the integrated UI with configured Vercel functions and Judge0. Review mobile layout, draft switching, and result rendering before opening the integration PR.

## 9. Deployment Requirements

- Use the repository root as the Vercel project root. Member 2's layout puts the handlers at `api/execute.js` and `api/submissions/[token].js` alongside the Vite frontend, whose `npm run build` writes static assets to `dist/`. The client uses relative `/api` paths, so the expected deployment serves the frontend and functions on the same origin.
- Configure the server-side variables in Section 5 for each intended Vercel environment. For local full-stack testing, Member 2 documents `npx vercel dev` and a local `.env.local` based on `.env.example`. Keep provider credentials out of browser code and `VITE_` variables. Plain `npm run dev` serves the frontend only.
- Verify the actual Vercel project, deployment targets, Node runtime, build settings, and routing. The branch contains no `vercel.json` or deployment evidence. The chosen runtime needs to support the Node handler and the service's built-in `fetch` and `AbortSignal.timeout`.
- Confirm Judge0 connectivity, language IDs and versions, provider credentials if required, and the limits applied by the provider. The handlers contain no application-level authentication or rate limiting. Verify any access controls, quotas, and rate limits expected for the deployment.

Source: [Member 2 backend setup](https://github.com/Tahiya-296/CodeVerse/blob/00eb401a131e46cb0de9b985430e6ce5c3b04ce3/member-2/README.md)

## 10. Final Pending Checklist

- [ ] Integrate both member branches with current `main`, resolve overlaps, and review the combined changes.
- [ ] Connect the combined frontend to the API and verify polling, status transitions, and diagnostics.
- [ ] Verify successful C execution.
- [ ] Verify successful C++ execution.
- [ ] Verify successful Java execution.
- [ ] Verify that a program receives and uses multiline Standard Input.
- [ ] Verify that a compilation failure appears in the Compilation panel.
- [ ] Verify that a runtime failure appears in the Runtime panel.
- [ ] Verify timeout and backend error handling.
- [ ] Configure and deploy the integrated frontend and API functions on Vercel.
- [ ] Verify the deployed browser-to-Vercel-to-Judge0 flow end to end.
