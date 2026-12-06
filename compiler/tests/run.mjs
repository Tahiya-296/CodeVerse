import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const windows = process.platform === 'win32'
const buildDirectory = new URL('../build/', import.meta.url)
const executable = fileURLToPath(new URL('codeverse-parse' + (windows ? '.exe' : ''), buildDirectory))
const workspace = readFileSync(new URL('../../src/components/CompilerWorkspace.jsx', import.meta.url), 'utf8')
const starters = workspace.match(/^const starterCode = \{([\s\S]*?)^\}\r?\n\r?\n/m)?.[1]
assert.ok(starters, 'The frontend starter programs must be available for verification')
let passed = 0

function starter(language) {
  const raw = starters.split(`  ${language}: \``)[1]?.split('`,')[0]
  assert.ok(raw, `The frontend ${language} starter must exist`)
  const normalized = raw.replace(/\r\n?/g, '\n')
  assert.doesNotMatch(normalized.replaceAll('\\\\', ''), /\\|\$\{/,
    'The starter reader expects plain template content with doubled backslashes')
  return normalized.replaceAll('\\\\', '\\')
}

function check(label, language, source, diagnostic) {
  const result = spawnSync(executable, [language], { input: source, encoding: 'utf8', timeout: 5000 })
  if (result.error) throw result.error
  assert.equal(result.signal, null, label)
  assert.equal(result.status, diagnostic ? 1 : 0, `${label}\n${result.stderr}`)
  if (diagnostic) {
    assert.match(result.stderr, diagnostic, label)
    assert.equal(result.stdout, '', label)
  } else {
    assert.match(result.stdout, /Parsed .* successfully/, label)
    assert.equal(result.stderr, '', label)
  }
  passed += 1
  console.log(`PASS ${label}`)
}

check('C frontend starter', 'c', starter('c'))
check('C declarations, arithmetic, control flow and formatted I/O', 'c', `
#include <stdio.h>
int main(void) {
  int x = 2 + 3 * 4;
  int y;
  scanf("%d %d", &x, &y);
  if (x >= 1) { printf("x=%d%%, y=%d\\n", x, y); } else x = 1;
  while (x > 0) x = x - 1;
  return 0;
}`)
check('C invalid character', 'c', 'int main(void) { return @; }',
  /:1:25: lexical error: unexpected character '@'/)
check('C missing semicolon', 'c', 'int main(void) { printf("hi") }',
  /:1:31: syntax error:.*expecting.*';'/)
check('C unexpected token', 'c', 'int main(void) { else return 0; }',
  /:1:18: syntax error:.*unexpected else/)
check('C malformed expression', 'c', 'int main(void) { int n = 2 * ; }',
  /:1:30: syntax error:.*unexpected ';'/)
check('C unsupported format', 'c', 'int main(void) { printf("%s", 2); }',
  /:1:25: syntax error: printf supports only %d and %%/)

if (process.argv.includes('--c-only')) process.exit(0)

check('C++ frontend starter', 'cpp', starter('cpp'))
check('C++ declarations, arithmetic, blocks and stream I/O', 'cpp', `
#include <iostream>
int main() {
  int x;
  int y = -10 % 3;
  std :: cin >> x >> y;
  if (x != y) std::cout << "x=" << x + 1 << '\\n'; else { y = x; }
  while (x <= y) { x = x + 1; }
  return x;
}`)
check('C++ invalid character with CRLF and tab', 'cpp',
  'int main() {\r\n\tstd::cout << @;\r\n}',
  /:2:15: lexical error: unexpected character '@'/)
check('C++ missing semicolon', 'cpp', 'int main() { std::cin >> x }',
  /:1:28: syntax error:.*unexpected '}'/)
check('C++ unexpected stream operator', 'cpp', 'int main() { std::cout >> x; }',
  /:1:14: syntax error: expected std::cin/)
check('C++ malformed expression', 'cpp', 'int main() { std::cout << (1 + ); }',
  /:1:32: syntax error:.*unexpected '\)'/)
check('C++ stream rejected in C mode', 'c', 'int main(void) { std::cout << 1; }',
  /:1:18: syntax error:.*available in C\+\+ mode/)
check('C printf rejected in C++ mode', 'cpp', 'int main() { printf("%d", 1); }',
  /:1:14: syntax error:.*available in C mode/)

if (process.argv.includes('--cpp-only')) process.exit(0)

const javaProgram = body => `public class Main {
  public static void main(String[] args) {
${body}
  }
}`

check('Java frontend starter', 'java', starter('java'))
check('Java declarations, arithmetic, control flow, Scanner and println', 'java',
  'import java.util.Scanner;\n' + javaProgram(`
    Scanner keyboard = new Scanner(System.in);
    int n = keyboard.nextInt();
    int x;
    x = keyboard.nextInt();
    if (n == x) System.out.println("matched"); else x = n * 2;
    while (x > 0) { x = x - 1; }
    System.out.println(x + 1);
    return;`))
check('Java invalid character', 'java', javaProgram('    int n = @;'),
  /:3:13: lexical error: unexpected character '@'/)
check('Java missing semicolon', 'java', javaProgram('    System.out.println(1)'),
  /:4:3: syntax error:.*expecting.*';'/)
check('Java unexpected token', 'java', javaProgram('    else System.out.println(1);'),
  /:3:5: syntax error:.*unexpected else/)
check('Java malformed expression', 'java', javaProgram('    int n = 2 * ;'),
  /:3:17: syntax error:.*unexpected ';'/)
check('Java rejects a read without a declared Scanner', 'java',
  javaProgram('    int n = keyboard.nextInt();'),
  /:3:13: syntax error: nextInt\(\) must use the Scanner/)
check('Java rejects a different Scanner receiver', 'java',
  'import java.util.Scanner;\n' + javaProgram('    Scanner keyboard = new Scanner(System.in);\n    int n = other.nextInt();'),
  /:5:13: syntax error: nextInt\(\) must use the Scanner/)
check('Java rejects Scanner setup without its import', 'java',
  javaProgram('    Scanner keyboard = new Scanner(System.in);'),
  /:3:5: syntax error: Scanner setup requires import/)
check('Java rejects nextLine', 'java',
  'import java.util.Scanner;\n' + javaProgram('    Scanner keyboard = new Scanner(System.in);\n    int n = keyboard.nextLine();'),
  /:5:22: syntax error: expected nextInt\(\)/)
check('Java println rejected in C++ mode', 'cpp',
  'int main() { System.out.println(1); }',
  /:1:14: syntax error:.*available in Java mode/)

for (const source of ['c', 'cpp', 'java']) {
  for (const mode of ['c', 'cpp', 'java']) {
    // In C, "public" can start a wrapper-free assignment. "class" then fails.
    if (mode !== source) check(`${source} starter rejected in ${mode} mode`, mode, starter(source),
      source === 'java' && mode === 'c' ? /:1:8: syntax error:/ : /:1:1: syntax error:/)
  }
}

check('Unterminated block comment has its opening position', 'c',
  'int main() {\r  /* unfinished\r\n}', /:2:3: lexical error: unterminated block comment/)
check('Unterminated string stays a lexical error', 'c',
  'int main() { printf("unfinished\n); }', /:1:21: lexical error: unterminated string literal/)
check('Bad literal escape stays a lexical error', 'cpp',
  'int main() { std::cout << "\\q"; }', /:1:27: lexical error: unsupported escape sequence/)
check('Premature EOF reports the end position', 'java',
  'public class Main {\n  public static void main(String[] args) {\n', /:3:1: syntax error:.*end of input/)
check('Unexpected trailing token rejects an otherwise valid program', 'c',
  'int main() {} int', /:1:15: syntax error:.*unexpected int/)
check('Increment does not masquerade as two unary operators', 'cpp',
  'int main() { int n = ++x; }', /:1:22: syntax error:.*unsupported operator/)
check('A reserved keyword cannot be used as an integer name', 'java',
  javaProgram('    int boolean;'), /:3:9: syntax error:.*unexpected boolean/)
check('C include directive requires its own line', 'c',
  '#include <stdio.h> int main() {}', /:1:20: syntax error: start main on a new line/)
check('C scanf conversion count must match target count', 'c',
  'int main() { scanf("%d %d", &x); }', /:1:20: syntax error:.*one &identifier for each %d/)
check('Scanner setup must be the first statement', 'java',
  'import java.util.Scanner;\n' + javaProgram('    int n; Scanner s = new Scanner(System.in);'),
  /:4:20: syntax error:/)
check('Scanner read cannot be embedded in arithmetic', 'java',
  'import java.util.Scanner;\n' + javaProgram('    Scanner s = new Scanner(System.in);\n    int n = s.nextInt() + 1;'),
  /:5:25: syntax error:.*expecting.*';'/)

for (const language of ['c', 'cpp', 'java']) {
  const booleanType = language === 'java' ? 'boolean' : 'bool'
  const otherBooleanType = language === 'java' ? 'bool' : 'boolean'
  check(language + ' wrapper-free typed declarations, control flow and shared print', language, [
    '{',
    '  int main = 0;',
    '  float value = 1.e2 + .25 + 3E-2;',
    '  ' + booleanType + ' active = true;',
    '  for (int i = 0; active && i < 2; i = i + 1) {',
    '    if (!false || i == 1) print(value); else print(main);',
    '  }',
    '  for (main = 0; main < 2; main = main + 1) print(main);',
    '  while (active) active = false;',
    '  if (active) print(active);',
    '}',
  ].join('\n'))
  check(language + ' allows the other Boolean spelling as an identifier', language,
    'int ' + otherBooleanType + ' = 1; print(' + otherBooleanType + ');')
  check(language + ' rejects the other Boolean declaration spelling', language,
    otherBooleanType + ' active = true;', /:1:\d+: syntax error:/)
  check(language + ' requires a for condition', language,
    'for (int i = 0; ; i = i + 1) print(i);', /:1:17: syntax error:.*unexpected ';'/)
  check(language + ' requires an assignment for the for update', language,
    'for (int i = 0; i < 2; i + 1) print(i);', /:1:\d+: syntax error:.*unexpected '\+'/)
  check(language + ' reports invalid logical syntax', language,
    'print(true && );', /:1:15: syntax error:.*unexpected '\)'/)
  check(language + ' requires exactly one shared print expression', language,
    'print(1, 2);', /:1:8: syntax error:.*unexpected ','/)
}

check('C++ rejects a C-style main parameter list without a header', 'cpp',
  'int main(void) {}', /:1:10: syntax error:.*main\(void\).*C mode/)
check('Java rejects a C-style main wrapper without a header', 'java',
  'int main() {}', /:1:9: syntax error:.*unexpected '\('/)
check('C rejects a C++ output statement in wrapper-free source', 'c',
  'std::cout << 1;', /:1:1: syntax error:.*available in C\+\+ mode/)
check('C++ rejects a Java output statement in wrapper-free source', 'cpp',
  'System.out.println(1);', /:1:1: syntax error:.*available in Java mode/)

console.log(`Passed ${passed} parser CLI checks.`)
const astExecutable = fileURLToPath(new URL('ast-test' + (windows ? '.exe' : ''), buildDirectory))
const ast = spawnSync(astExecutable, [], { stdio: 'inherit', timeout: 5000 })
if (ast.error) throw ast.error
assert.equal(ast.signal, null)
assert.equal(ast.status, 0, 'AST integration checks')
