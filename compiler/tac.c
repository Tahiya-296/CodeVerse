#include "tac.h"

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum { O_SYMBOL, O_TEMP, O_INTEGER } OperandKind;
typedef struct { OperandKind kind; int64_t value; } Operand;
typedef enum { I_DECLARE, I_MOVE, I_BINARY, I_NEGATE, I_PRINT } InstructionKind;
typedef struct {
    InstructionKind kind;
    int op;
    Operand dst, left, right;
} Instruction;
struct TacProgram { Instruction *items; size_t count, capacity; int next_temp; };
typedef struct { TacProgram *program; const SemanticResult *semantic; TacDiagnostic *diagnostic; TacStatus status; } Generator;

static void fail(Generator *g, TacStatus status, CvSpan span, const char *message)
{
    if (g->status != TAC_STATUS_OK) return;
    g->status = status;
    if (g->diagnostic) {
        g->diagnostic->status = status;
        g->diagnostic->span = span;
        snprintf(g->diagnostic->message, sizeof g->diagnostic->message, "%s", message);
    }
}

static bool emit(Generator *g, Instruction i, CvSpan span)
{
    TacProgram *p = g->program;
    if (p->count == p->capacity) {
        size_t n = p->capacity ? p->capacity * 2 : 16;
        if (n < p->capacity || n > SIZE_MAX / sizeof *p->items) {
            fail(g, TAC_STATUS_OUT_OF_MEMORY, span, "TAC instruction list is too large"); return false;
        }
        Instruction *items = realloc(p->items, n * sizeof *items);
        if (!items) { fail(g, TAC_STATUS_OUT_OF_MEMORY, span, "not enough memory for TAC"); return false; }
        p->items = items; p->capacity = n;
    }
    p->items[p->count++] = i; return true;
}

static const SemanticAnnotation *annotation(Generator *g, const CvAst *n)
{
    const SemanticAnnotation *a = semantic_get_annotation(g->semantic, n);
    if (!a) fail(g, TAC_STATUS_MISSING_BINDING, n ? n->span : (CvSpan){0}, "semantic annotation is missing");
    else if (a->inferred_type == TYPE_ERROR && n->kind != CV_AST_DECLARE && n->kind != CV_AST_ASSIGN)
        fail(g, TAC_STATUS_SEMANTIC_FAILED, n->span, "expression has an error semantic type");
    return a;
}

static bool slot(Generator *g, const CvAst *n, bool target, Operand *out)
{
    const SemanticAnnotation *a = annotation(g, n);
    if (!a) return false;
    int id = target ? a->target_symbol_id : a->resolved_symbol_id;
    if (id < 0) { fail(g, TAC_STATUS_MISSING_BINDING, n->span, target ? "declaration or assignment has no target symbol binding" : "identifier has no resolved symbol binding"); return false; }
    const Symbol *s = semantic_get_symbol(g->semantic, id);
    if (!s) { fail(g, TAC_STATUS_MISSING_BINDING, n->span, "semantic symbol slot is missing"); return false; }
    if (s->data_type != TYPE_INT) { fail(g, TAC_STATUS_UNSUPPORTED_NODE, n->span, "TAC Stage 1 supports integer slots only"); return false; }
    *out = (Operand){O_SYMBOL, id}; return true;
}

static bool reads_symbol(Generator *g, const CvAst *n, int id)
{
    if (!n || g->status != TAC_STATUS_OK) return false;
    if (n->kind == CV_AST_IDENTIFIER) {
        const SemanticAnnotation *a = semantic_get_annotation(g->semantic, n);
        return a && a->resolved_symbol_id == id;
    }
    switch (n->kind) {
    case CV_AST_BINARY: return reads_symbol(g,n->as.binary.left,id) || reads_symbol(g,n->as.binary.right,id);
    case CV_AST_UNARY: return reads_symbol(g,n->as.unary.operand,id);
    default: return false;
    }
}

static bool integer_value(Generator *g, const CvAst *n, bool negative, int64_t *v)
{
    const char *s = n->as.text;
    uintmax_t x = 0, limit = negative ? (uintmax_t)INT32_MAX + 1u : (uintmax_t)INT32_MAX;
    if (!s || !*s) { fail(g,TAC_STATUS_INTEGER_RANGE,n->span,"invalid integer literal"); return false; }
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') { fail(g,TAC_STATUS_INTEGER_RANGE,n->span,"invalid integer literal"); return false; }
        unsigned d = (unsigned)(*s - '0');
        if (x > (limit - d) / 10u) { fail(g,TAC_STATUS_INTEGER_RANGE,n->span,"integer literal is outside signed 32-bit range"); return false; }
        x = x * 10u + d;
    }
    *v = negative ? (x == (uintmax_t)INT32_MAX + 1u ? INT32_MIN : -(int64_t)x) : (int64_t)x;
    return true;
}

static Operand temp(Generator *g, CvSpan span)
{
    if (g->program->next_temp < 0 || g->program->next_temp == INT_MAX) {
        fail(g,TAC_STATUS_OUT_OF_MEMORY,span,"too many TAC temporaries");
        return (Operand){O_INTEGER,0};
    }
    return (Operand){O_TEMP, g->program->next_temp++};
}

static Operand expression(Generator *, const CvAst *);
static Operand expression(Generator *g, const CvAst *n)
{
    Operand bad = {O_INTEGER,0};
    if (!n || g->status != TAC_STATUS_OK) return bad;
    const SemanticAnnotation *a = semantic_get_annotation(g->semantic, n);
    if (!a) { fail(g,TAC_STATUS_MISSING_BINDING,n->span,"semantic annotation is missing"); return bad; }
    if (a->inferred_type != TYPE_INT) { fail(g,TAC_STATUS_UNSUPPORTED_NODE,n->span,"TAC Stage 1 supports integer expressions only"); return bad; }
    if (n->kind == CV_AST_INTEGER) {
        int64_t v; if (integer_value(g,n,false,&v)) return (Operand){O_INTEGER,v}; return bad;
    }
    if (n->kind == CV_AST_IDENTIFIER) { Operand v; if (slot(g,n,false,&v)) return v; return bad; }
    if (n->kind == CV_AST_UNARY && (n->as.unary.op == CV_OP_POSITIVE || n->as.unary.op == CV_OP_NEGATIVE)) {
        const CvAst *arg=n->as.unary.operand;
        if (n->as.unary.op == CV_OP_POSITIVE) return expression(g,arg);
        if (arg && arg->kind == CV_AST_INTEGER) {
            int64_t v; if (integer_value(g,arg,true,&v)) return (Operand){O_INTEGER,v}; return bad;
        }
        Operand v=expression(g,arg); if(g->status!=TAC_STATUS_OK)return bad;
        Operand dst=temp(g,n->span); emit(g,(Instruction){I_NEGATE,0,dst,v,{0}},n->span); return dst;
    }
    if (n->kind == CV_AST_BINARY) {
        int op;
        switch(n->as.binary.op) { case CV_OP_ADD:op='+';break;case CV_OP_SUBTRACT:op='-';break;case CV_OP_MULTIPLY:op='*';break;case CV_OP_DIVIDE:op='/';break;case CV_OP_REMAINDER:op='%';break;default:fail(g,TAC_STATUS_UNSUPPORTED_NODE,n->span,"unsupported operator in TAC Stage 1");return bad; }
        Operand l=expression(g,n->as.binary.left); if(g->status!=TAC_STATUS_OK)return bad;
        Operand r=expression(g,n->as.binary.right); if(g->status!=TAC_STATUS_OK)return bad;
        Operand dst=temp(g,n->span); emit(g,(Instruction){I_BINARY,op,dst,l,r},n->span); return dst;
    }
    fail(g,TAC_STATUS_UNSUPPORTED_NODE,n->span,"unsupported expression in TAC Stage 1"); return bad;
}

static void statement(Generator *g, const CvAst *n)
{
    for (; n && g->status==TAC_STATUS_OK; n=n->next) {
        switch(n->kind) {
        case CV_AST_BLOCK: statement(g,n->as.block.statements); break;
        case CV_AST_DECLARE: {
            const SemanticAnnotation *a=semantic_get_annotation(g->semantic,n); if(!a){fail(g,TAC_STATUS_MISSING_BINDING,n->span,"semantic annotation is missing");break;}
            if(!n->as.declaration.initializer){fail(g,TAC_STATUS_UNINITIALIZED_DECLARATION,n->span,"declaration without an initializer is not supported in TAC Stage 1");break;}
            Operand dst; if(!slot(g,n,true,&dst))break;
            if(reads_symbol(g,n->as.declaration.initializer,(int)dst.value)){fail(g,TAC_STATUS_SELF_REFERENCING_INITIALIZER,n->as.declaration.initializer->span,"initializer reads its own declaration target");break;}
            emit(g,(Instruction){I_DECLARE,0,dst,{0},{0}},n->span);
            Operand val=expression(g,n->as.declaration.initializer); if(g->status==TAC_STATUS_OK)emit(g,(Instruction){I_MOVE,0,dst,val,{0}},n->span); break;
        }
        case CV_AST_ASSIGN: {
            Operand dst; if(!slot(g,n,true,&dst))break;
            Operand val=expression(g,n->as.assignment.value); if(g->status==TAC_STATUS_OK)emit(g,(Instruction){I_MOVE,0,dst,val,{0}},n->span); break;
        }
        case CV_AST_OUTPUT: {
            const CvAst *item=n->as.output.items;
            if(!item || item->next || !n->as.output.newline){fail(g,TAC_STATUS_UNSUPPORTED_NODE,n->span,"TAC Stage 1 supports one printed expression followed by a newline");break;}
            if(item->kind==CV_AST_TEXT){fail(g,TAC_STATUS_UNSUPPORTED_NODE,item->span,"text output is not supported in TAC Stage 1");break;}
            Operand val=expression(g,item); if(g->status==TAC_STATUS_OK)emit(g,(Instruction){I_PRINT,0,{0},val,{0}},n->span); break;
        }
        default: fail(g,TAC_STATUS_UNSUPPORTED_NODE,n->span,"unsupported statement in TAC Stage 1"); break;
        }
    }
}

TacStatus tac_generate(const CvParseResult *parse_result,const SemanticResult *semantic,TacProgram **out,TacDiagnostic *diagnostic)
{
    if(out)*out=NULL;
    if(diagnostic)memset(diagnostic,0,sizeof *diagnostic);
    if(!out || !parse_result || !semantic){if(diagnostic){diagnostic->status=TAC_STATUS_INVALID_ARGUMENT;snprintf(diagnostic->message,sizeof diagnostic->message,"invalid TAC generator argument");}return TAC_STATUS_INVALID_ARGUMENT;}
    Generator g={0};g.program=calloc(1,sizeof *g.program);g.semantic=semantic;g.diagnostic=diagnostic;g.status=TAC_STATUS_OK;
    if(!g.program){if(diagnostic){diagnostic->status=TAC_STATUS_OUT_OF_MEMORY;snprintf(diagnostic->message,sizeof diagnostic->message,"not enough memory for TAC program");}return TAC_STATUS_OUT_OF_MEMORY;}
    if(!parse_result->root || parse_result->diagnostic.stage!=CV_DIAGNOSTIC_NONE){fail(&g,TAC_STATUS_PARSE_FAILED,parse_result->diagnostic.span,"TAC generation requires a successful parse");}
    else if(!semantic->success || semantic->diagnostic_count){fail(&g,TAC_STATUS_SEMANTIC_FAILED,parse_result->root->span,"TAC generation requires successful semantic analysis");}
    else if(parse_result->root->kind!=CV_AST_PROGRAM){fail(&g,TAC_STATUS_UNSUPPORTED_NODE,parse_result->root->span,"expected an AST V2 program root");}
    else statement(&g,parse_result->root->as.program.body);
    if(g.status!=TAC_STATUS_OK){tac_program_dispose(g.program);return g.status;}
    if(diagnostic)diagnostic->status=TAC_STATUS_OK;
    *out=g.program;return TAC_STATUS_OK;
}

void tac_program_dispose(TacProgram *p){if(p){free(p->items);free(p);}}
size_t tac_program_instruction_count(const TacProgram *p){return p?p->count:0;}
static bool write_operand(FILE *f,Operand x){switch(x.kind){case O_SYMBOL:return fprintf(f,"s%" PRId64,x.value)>=0;case O_TEMP:return fprintf(f,"t%" PRId64,x.value)>=0;case O_INTEGER:return fprintf(f,"#%" PRId64,x.value)>=0;}return false;}
bool tac_program_write(FILE *f,const TacProgram *p)
{
    if(!f||!p)return false;
    for(size_t i=0;i<p->count;i++){const Instruction *x=&p->items[i];int ok=0;
        switch(x->kind){case I_DECLARE:ok=fputs("decl ",f)>=0&&write_operand(f,x->dst)&&fputc('\n',f)!=EOF;break;
        case I_MOVE:ok=write_operand(f,x->dst)&&fputs(" = ",f)>=0&&write_operand(f,x->left)&&fputc('\n',f)!=EOF;break;
        case I_BINARY:ok=write_operand(f,x->dst)&&fputs(" = ",f)>=0&&write_operand(f,x->left)&&fprintf(f," %c ",x->op)>=0&&write_operand(f,x->right)&&fputc('\n',f)!=EOF;break;
        case I_NEGATE:ok=write_operand(f,x->dst)&&fputs(" = -",f)>=0&&write_operand(f,x->left)&&fputc('\n',f)!=EOF;break;
        case I_PRINT:ok=fputs("print ",f)>=0&&write_operand(f,x->left)&&fputs("\\n\n",f)>=0;break;}
        if(!ok)return false;
    }return !ferror(f);
}

static bool runtime_read_operand(const TacProgram *p, const int32_t *slots,
                                 const unsigned char *slot_initialized,
                                 const int32_t *temps,
                                 const unsigned char *temp_initialized,
                                 Operand operand, int32_t *value,
                                 TacRuntimeDiagnostic *diagnostic)
{
    if (operand.kind == O_INTEGER) {
        if (operand.value < INT32_MIN || operand.value > INT32_MAX) {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "TAC integer operand is outside signed 32-bit range");
            return false;
        }
        *value = (int32_t)operand.value;
        return true;
    }
    if (operand.kind == O_SYMBOL || operand.kind == O_TEMP) {
        int64_t id = operand.value;
        if (id < 0 || (uint64_t)id > SIZE_MAX) {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "TAC contains an invalid storage operand");
            return false;
        }
        size_t index = (size_t)id;
        if (operand.kind == O_SYMBOL) {
            if (!slot_initialized[index]) {
                diagnostic->status = TAC_RUNTIME_UNINITIALIZED_SLOT;
                snprintf(diagnostic->message, sizeof diagnostic->message,
                         "TAC read an uninitialized symbol slot");
                return false;
            }
            *value = slots[index];
            return true;
        }
        if (!temp_initialized[index]) {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "TAC read an uninitialized temporary");
            return false;
        }
        *value = temps[index];
        return true;
    }
    (void)p;
    diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
    snprintf(diagnostic->message, sizeof diagnostic->message,
             "TAC instruction has an invalid value operand");
    return false;
}

TacRuntimeStatus tac_program_execute(const TacProgram *p, FILE *output,
                                     TacRuntimeDiagnostic *diagnostic)
{
    if (diagnostic) {
        diagnostic->status = TAC_RUNTIME_OK;
        diagnostic->message[0] = '\0';
    }
    if (!p || !output || !diagnostic) {
        if (diagnostic) {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "invalid TAC runtime argument");
        }
        return TAC_RUNTIME_INVALID_PROGRAM;
    }

    size_t slot_count = 1, temp_count = 1;
    for (size_t i = 0; i < p->count; ++i) {
        const Instruction *x = &p->items[i];
        Operand values[] = {x->dst, x->left, x->right};
        for (size_t j = 0; j < sizeof values / sizeof values[0]; ++j) {
            if (values[j].value < 0) continue;
            uint64_t needed = (uint64_t)values[j].value + 1u;
            if (values[j].kind == O_SYMBOL && needed > slot_count) {
                if (needed > SIZE_MAX) goto out_of_memory;
                slot_count = (size_t)needed;
            } else if (values[j].kind == O_TEMP && needed > temp_count) {
                if (needed > SIZE_MAX) goto out_of_memory;
                temp_count = (size_t)needed;
            }
        }
    }
    if (slot_count > SIZE_MAX / sizeof(int32_t) ||
        temp_count > SIZE_MAX / sizeof(int32_t)) goto out_of_memory;
    int32_t *slots = calloc(slot_count, sizeof *slots);
    unsigned char *slot_initialized = calloc(slot_count, sizeof *slot_initialized);
    int32_t *temps = calloc(temp_count, sizeof *temps);
    unsigned char *temp_initialized = calloc(temp_count, sizeof *temp_initialized);
    if (!slots || !slot_initialized || !temps || !temp_initialized) {
        free(slots); free(slot_initialized); free(temps); free(temp_initialized);
        goto out_of_memory;
    }

    for (size_t i = 0; i < p->count; ++i) {
        const Instruction *x = &p->items[i];
        int32_t left, right;
        int64_t result;
        unsigned char *initialized = NULL;
        int32_t *storage = NULL;
        if (x->kind == I_DECLARE) {
            if (x->dst.kind != O_SYMBOL || x->dst.value < 0 ||
                (uint64_t)x->dst.value >= slot_count) {
                diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
                snprintf(diagnostic->message, sizeof diagnostic->message,
                         "TAC declaration has an invalid symbol slot");
                goto runtime_failure;
            }
            slot_initialized[(size_t)x->dst.value] = 0;
            continue;
        }
        if (x->kind == I_PRINT) {
            if (!runtime_read_operand(p, slots, slot_initialized, temps,
                                      temp_initialized, x->left, &left, diagnostic))
                goto runtime_failure;
            if (fprintf(output, "%" PRId32 "\n", left) < 0) {
                diagnostic->status = TAC_RUNTIME_OUTPUT_ERROR;
                snprintf(diagnostic->message, sizeof diagnostic->message,
                         "could not write program output");
                goto runtime_failure;
            }
            continue;
        }
        if (x->kind == I_MOVE) {
            if (!runtime_read_operand(p, slots, slot_initialized, temps,
                                      temp_initialized, x->left, &left, diagnostic))
                goto runtime_failure;
            result = left;
        } else if (x->kind == I_NEGATE) {
            if (!runtime_read_operand(p, slots, slot_initialized, temps,
                                      temp_initialized, x->left, &left, diagnostic))
                goto runtime_failure;
            result = -(int64_t)left;
        } else if (x->kind == I_BINARY) {
            if (!runtime_read_operand(p, slots, slot_initialized, temps,
                                      temp_initialized, x->left, &left, diagnostic) ||
                !runtime_read_operand(p, slots, slot_initialized, temps,
                                      temp_initialized, x->right, &right, diagnostic))
                goto runtime_failure;
            switch (x->op) {
            case '+': result = (int64_t)left + right; break;
            case '-': result = (int64_t)left - right; break;
            case '*': result = (int64_t)left * right; break;
            case '/':
                if (right == 0) {
                    diagnostic->status = TAC_RUNTIME_DIVISION_BY_ZERO;
                    snprintf(diagnostic->message, sizeof diagnostic->message,
                             "division by zero");
                    goto runtime_failure;
                }
                result = left == INT32_MIN && right == -1
                       ? (int64_t)INT32_MAX + 1 : left / right;
                break;
            case '%':
                if (right == 0) {
                    diagnostic->status = TAC_RUNTIME_DIVISION_BY_ZERO;
                    snprintf(diagnostic->message, sizeof diagnostic->message,
                             "remainder by zero");
                    goto runtime_failure;
                }
                result = left == INT32_MIN && right == -1 ? 0 : left % right;
                break;
            default:
                diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
                snprintf(diagnostic->message, sizeof diagnostic->message,
                         "TAC contains an unsupported arithmetic operator");
                goto runtime_failure;
            }
        } else {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "demo runtime does not execute control-flow TAC");
            goto runtime_failure;
        }
        if (result < INT32_MIN || result > INT32_MAX) {
            diagnostic->status = TAC_RUNTIME_OVERFLOW;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "signed 32-bit integer overflow");
            goto runtime_failure;
        }
        if (x->dst.kind == O_SYMBOL && x->dst.value >= 0 &&
            (uint64_t)x->dst.value < slot_count) {
            storage = slots;
            initialized = slot_initialized;
        } else if (x->dst.kind == O_TEMP && x->dst.value >= 0 &&
                   (uint64_t)x->dst.value < temp_count) {
            storage = temps;
            initialized = temp_initialized;
        } else {
            diagnostic->status = TAC_RUNTIME_INVALID_PROGRAM;
            snprintf(diagnostic->message, sizeof diagnostic->message,
                     "TAC instruction has an invalid destination");
            goto runtime_failure;
        }
        storage[(size_t)x->dst.value] = (int32_t)result;
        initialized[(size_t)x->dst.value] = 1;
    }
    free(slots); free(slot_initialized); free(temps); free(temp_initialized);
    return TAC_RUNTIME_OK;

runtime_failure:
    free(slots); free(slot_initialized); free(temps); free(temp_initialized);
    return diagnostic->status;

out_of_memory:
    diagnostic->status = TAC_RUNTIME_OUT_OF_MEMORY;
    snprintf(diagnostic->message, sizeof diagnostic->message,
             "not enough memory for TAC runtime storage");
    return diagnostic->status;
}
