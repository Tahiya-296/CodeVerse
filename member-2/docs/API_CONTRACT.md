# CodeVerse API contract

This contract is designed around the current frontend in `src/components/CompilerWorkspace.jsx`. The existing language selector emits `c`, `cpp`, or `java`; the editor draft maps to `sourceCode`; standard input state maps to `input`. The current Run handler is still a placeholder; connecting it to these routes is a later integration task.

## Create a submission

`POST /api/execute`

Content type: `application/json`

Request:

```json
{
  "language": "cpp",
  "sourceCode": "#include <iostream>\\nint main(){std::cout << \\"Hello\\";} ",
  "input": ""
}
```

`language` must be one of `c`, `cpp`, or `java`. `sourceCode` must be a non-empty string. `input` is optional and defaults to the empty string. Source code is limited to 100 KiB and stdin to 64 KiB; the complete JSON body is limited to 180 KiB. The endpoint accepts only `Content-Type: application/json` and validates a supplied `Content-Length` header.

Success creates a Judge0 submission and returns HTTP 202 with its token. It does not mean the program has finished or executed successfully:

```json
{
  "success": true,
  "token": "<judge0-submission-token>",
  "status": "Processing"
}
```

The endpoint must not return provider credentials or internal stack traces.

## Retrieve a result

`GET /api/submissions/:token`

Responses are sent with `Cache-Control: no-store`. Judge0 status IDs 1 (`In Queue`) and 2 (`Processing`) are returned with `processing: true`. Any other valid Judge0 status is treated as a completed result with `processing: false`; the Judge0 status description and available result fields are passed through without claiming that compilation or execution succeeded.

While Judge0 is processing, return HTTP 200 with:

```json
{
  "success": true,
  "token": "<judge0-submission-token>",
  "status": "Processing",
  "processing": true,
  "stdout": null,
  "stderr": null,
  "compileOutput": null,
  "message": null,
  "executionTime": null,
  "memory": null
}
```

When complete, return HTTP 200 with the same result fields and `processing: false`. `status` is Judge0's actual status description, such as `Accepted`, `Compilation Error`, `Runtime Error (NZEC)`, or `Time Limit Exceeded`. The server must preserve actual values when present and use `null` for absent optional fields.

```json
{
  "success": true,
  "token": "<judge0-submission-token>",
  "status": "Accepted",
  "processing": false,
  "stdout": "Hello",
  "stderr": null,
  "compileOutput": null,
  "message": null,
  "executionTime": "0.01",
  "memory": 1234
}
```

`stdout`, `stderr`, and `compileOutput` are separate so the UI can display normal output, runtime errors, and compiler diagnostics in the existing panels. A completed HTTP request does not imply that program execution succeeded; inspect `status`.

## Backend errors

Errors use this shape:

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

Expected codes include `INVALID_REQUEST`, `INVALID_CONTENT_TYPE`, `INVALID_CONTENT_LENGTH`, `INVALID_LANGUAGE`, `SOURCE_REQUIRED`, `SOURCE_TOO_LARGE`, `INPUT_TOO_LARGE`, `REQUEST_TOO_LARGE`, `INVALID_TOKEN`, `JUDGE0_NOT_CONFIGURED`, `JUDGE0_AUTH_FAILED`, `JUDGE0_RATE_LIMITED`, `JUDGE0_INVALID_RESPONSE`, `JUDGE0_UNAVAILABLE`, and `JUDGE0_TIMEOUT`. Validation errors use appropriate 4xx status codes, an unknown token is 404 when the provider confirms it, missing server configuration is 503, and provider/network failures are 502 or 504. The execution request must use `Content-Type: application/json`.

## Frontend integration

When frontend integration is implemented, the workspace should POST `{ language, sourceCode: drafts[language], input }`, poll the returned token using the result endpoint, and update its existing output/error panels. Polling should stop when `processing` is false or after a bounded timeout; result retrieval must not submit the program again.
