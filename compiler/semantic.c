#include "semantic.h"
#include "symbol_table.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SemanticResult *result;
    SymbolTable symbols;
    size_t annotation_capacity;
    size_t diagnostic_capacity;
    int current_scope_id;
    int next_scope_id;
    int failed;
} Analysis;

static void *reserve_array(void *items, size_t *capacity, size_t required,
                           size_t item_size)
{
    if (required <= *capacity)
        return items;
    size_t new_capacity = *capacity ? *capacity : 8;
    while (new_capacity < required) {
        if (new_capacity > SIZE_MAX / 2)
            return NULL;
        new_capacity *= 2;
    }
    if (item_size && new_capacity > SIZE_MAX / item_size)
        return NULL;
    void *grown = realloc(items, new_capacity * item_size);
    if (!grown)
        return NULL;
    *capacity = new_capacity;
    return grown;
}

static char *copy_string(const char *text)
{
    size_t length = strlen(text);
    if (length == SIZE_MAX)
        return NULL;
    char *copy = malloc(length + 1);
    if (copy)
        memcpy(copy, text, length + 1);
    return copy;
}

static int add_diagnostic(Analysis *analysis, const char *code,
                          const char *message, const CvAst *node)
{
    SemanticResult *result = analysis->result;
    if (result->diagnostic_count == INT_MAX) {
        analysis->failed = 1;
        return 0;
    }
    size_t needed = (size_t)result->diagnostic_count + 1;
    SemanticDiagnostic *items = reserve_array(
        result->diagnostics, &analysis->diagnostic_capacity, needed,
        sizeof *items);
    if (!items) {
        analysis->failed = 1;
        return 0;
    }
    result->diagnostics = items;
    char *owned_code = copy_string(code);
    char *owned_message = copy_string(message);
    if (!owned_code || !owned_message) {
        free(owned_code);
        free(owned_message);
        analysis->failed = 1;
        return 0;
    }
    result->diagnostics[result->diagnostic_count++] = (SemanticDiagnostic){
        owned_code, SEM_ERROR, owned_message,
        node ? node->span.first_line : 0,
        node ? node->span.first_column : 0
    };
    result->success = 0;
    return 1;
}

static int add_annotation(Analysis *analysis, const CvAst *node,
                          DataType type, int symbol_id, int target_symbol_id)
{
    SemanticResult *result = analysis->result;
    if (result->annotation_count == INT_MAX) {
        analysis->failed = 1;
        return 0;
    }
    size_t needed = (size_t)result->annotation_count + 1;
    SemanticAnnotation *items = reserve_array(
        result->annotations, &analysis->annotation_capacity, needed,
        sizeof *items);
    if (!items) {
        analysis->failed = 1;
        return 0;
    }
    result->annotations = items;
    result->annotations[result->annotation_count++] =
        (SemanticAnnotation){node, type, symbol_id, target_symbol_id};
    return 1;
}

static int is_numeric(DataType type)
{
    return type == TYPE_INT || type == TYPE_FLOAT;
}

static DataType convert_type(CvType type)
{
    switch (type) {
    case CV_TYPE_INT: return TYPE_INT;
    case CV_TYPE_FLOAT: return TYPE_FLOAT;
    case CV_TYPE_BOOL: return TYPE_BOOL;
    }
    return TYPE_ERROR;
}

static int name_exists_outside_visible_scopes(
    const Analysis *analysis, int scope_id, const char *name)
{
    if (!name || symbol_table_lookup_visible(&analysis->symbols, scope_id, name))
        return 0;
    for (size_t i = 0; i < analysis->symbols.symbol_count; ++i) {
        if (strcmp(analysis->symbols.symbols[i].name, name) == 0)
            return 1;
    }
    return 0;
}

static const Symbol *resolve_name(Analysis *analysis, const char *name,
                                  const CvAst *location)
{
    const Symbol *symbol = name
        ? symbol_table_lookup_visible(&analysis->symbols,
                                      analysis->current_scope_id, name)
        : NULL;
    if (symbol)
        return symbol;
    if (name_exists_outside_visible_scopes(
            analysis, analysis->current_scope_id, name)) {
        add_diagnostic(analysis, "SEM009",
                       "Identifier is declared but is outside its visible scope.",
                       location);
    } else {
        add_diagnostic(analysis, "SEM001", "Undeclared identifier.", location);
    }
    return NULL;
}

static DataType infer_expression(Analysis *analysis, const CvAst *node);
static int analyze_statement(Analysis *analysis, const CvAst *node);

static DataType infer_binary(Analysis *analysis, const CvAst *node)
{
    DataType left = infer_expression(analysis, node->as.binary.left);
    DataType right = infer_expression(analysis, node->as.binary.right);
    if (left == TYPE_ERROR || right == TYPE_ERROR)
        return TYPE_ERROR;

    CvOperator op = node->as.binary.op;
    if (op == CV_OP_ADD || op == CV_OP_SUBTRACT ||
        op == CV_OP_MULTIPLY || op == CV_OP_DIVIDE) {
        if (left == right && is_numeric(left))
            return left;
        add_diagnostic(analysis, "SEM005",
                       "Arithmetic operands must have the same numeric type.", node);
        return TYPE_ERROR;
    }
    if (op == CV_OP_REMAINDER) {
        if (left == TYPE_INT && right == TYPE_INT)
            return TYPE_INT;
        add_diagnostic(analysis, "SEM005",
                       "The remainder operator requires integer operands.", node);
        return TYPE_ERROR;
    }
    if (op == CV_OP_LT || op == CV_OP_LE || op == CV_OP_GT || op == CV_OP_GE) {
        if (left == right && is_numeric(left))
            return TYPE_BOOL;
        add_diagnostic(analysis, "SEM006",
                       "Ordered comparisons require matching numeric types.", node);
        return TYPE_ERROR;
    }
    if (op == CV_OP_EQ || op == CV_OP_NE) {
        if (left == right && (is_numeric(left) || left == TYPE_BOOL))
            return TYPE_BOOL;
        add_diagnostic(analysis, "SEM006",
                       "Equality operands must have the same supported type.", node);
        return TYPE_ERROR;
    }
    if (op == CV_OP_AND || op == CV_OP_OR) {
        if (left == TYPE_BOOL && right == TYPE_BOOL)
            return TYPE_BOOL;
        add_diagnostic(analysis, "SEM007",
                       "Logical operands must both have type bool.", node);
        return TYPE_ERROR;
    }
    add_diagnostic(analysis, "SEM005", "Unsupported binary operator.", node);
    return TYPE_ERROR;
}

static DataType infer_unary(Analysis *analysis, const CvAst *node)
{
    DataType operand = infer_expression(analysis, node->as.unary.operand);
    if (operand == TYPE_ERROR)
        return TYPE_ERROR;
    CvOperator op = node->as.unary.op;
    if (op == CV_OP_POSITIVE || op == CV_OP_NEGATIVE) {
        if (is_numeric(operand))
            return operand;
        add_diagnostic(analysis, "SEM005",
                       "Unary arithmetic requires a numeric operand.", node);
        return TYPE_ERROR;
    }
    if (op == CV_OP_NOT) {
        if (operand == TYPE_BOOL)
            return TYPE_BOOL;
        add_diagnostic(analysis, "SEM007",
                       "Logical NOT requires a bool operand.", node);
        return TYPE_ERROR;
    }
    add_diagnostic(analysis, "SEM007", "Unsupported unary operator.", node);
    return TYPE_ERROR;
}

static DataType infer_expression(Analysis *analysis, const CvAst *node)
{
    if (!node)
        return TYPE_ERROR;
    DataType type = TYPE_ERROR;
    int symbol_id = -1;
    switch (node->kind) {
    case CV_AST_INTEGER: type = TYPE_INT; break;
    case CV_AST_FLOAT: type = TYPE_FLOAT; break;
    case CV_AST_BOOL: type = TYPE_BOOL; break;
    case CV_AST_IDENTIFIER: {
        const Symbol *symbol = resolve_name(analysis, node->as.text, node);
        if (symbol) {
            type = symbol->data_type;
            symbol_id = symbol->symbol_id;
        }
        break;
    }
    case CV_AST_BINARY: type = infer_binary(analysis, node); break;
    case CV_AST_UNARY: type = infer_unary(analysis, node); break;
    case CV_AST_READ_INT: type = TYPE_INT; break;
    default:
        add_diagnostic(analysis, "SEM009",
                       "AST node is not a supported expression.", node);
        break;
    }
    add_annotation(analysis, node, type, symbol_id, -1);
    return type;
}

static int enter_scope(Analysis *analysis, const CvAst *location,
                       int *previous_scope_id)
{
    const Scope *parent = symbol_table_get_scope(
        &analysis->symbols, analysis->current_scope_id);
    if (!parent || analysis->next_scope_id <= 0) {
        analysis->failed = 1;
        return 0;
    }
    if (parent->depth == INT_MAX) {
        add_diagnostic(analysis, "SEM009",
                       "Maximum scope nesting depth exceeded.", location);
        return 0;
    }
    int scope_id = analysis->next_scope_id;
    int depth = parent->depth + 1;
    SymbolTableStatus status = symbol_table_add_scope(
        &analysis->symbols, scope_id, parent->scope_id, depth);
    if (status != SYMBOL_TABLE_OK) {
        if (status == SYMBOL_TABLE_OUT_OF_MEMORY)
            analysis->failed = 1;
        else
            add_diagnostic(analysis, "SEM009", "Unable to create nested scope.", location);
        return 0;
    }
    analysis->next_scope_id = scope_id == INT_MAX ? 0 : scope_id + 1;
    *previous_scope_id = analysis->current_scope_id;
    analysis->current_scope_id = scope_id;
    return 1;
}

static void leave_scope(Analysis *analysis, int previous_scope_id)
{
    analysis->current_scope_id = previous_scope_id;
}

static int analyze_block(Analysis *analysis, const CvAst *block, int create_scope)
{
    int previous_scope_id = analysis->current_scope_id;
    if (create_scope && !enter_scope(analysis, block, &previous_scope_id))
        return !analysis->failed;
    for (const CvAst *statement = block->as.block.statements;
         statement && !analysis->failed; statement = statement->next)
        analyze_statement(analysis, statement);
    if (create_scope)
        leave_scope(analysis, previous_scope_id);
    return !analysis->failed;
}

static int analyze_declaration(Analysis *analysis, const CvAst *node)
{
    DataType type = convert_type(node->as.declaration.type);
    if (type == TYPE_ERROR) {
        add_diagnostic(analysis, "SEM009", "Declaration has an invalid data type.", node);
        add_annotation(analysis, node, TYPE_ERROR, -1, -1);
        return !analysis->failed;
    }
    const Symbol *inserted_symbol = NULL;
    SymbolTableStatus status = symbol_table_insert(
        &analysis->symbols, analysis->current_scope_id,
        node->as.declaration.name, type, node->span.first_line,
        &inserted_symbol);
    int target_symbol_id = -1;
    if (status == SYMBOL_TABLE_DUPLICATE) {
        add_diagnostic(analysis, "SEM002",
                       "Variable is already declared in this scope.", node);
    } else if (status != SYMBOL_TABLE_OK) {
        analysis->failed = 1;
        return 0;
    } else {
        target_symbol_id = inserted_symbol->symbol_id;
    }
    const CvAst *initializer = node->as.declaration.initializer;
    if (initializer) {
        DataType initializer_type = infer_expression(analysis, initializer);
        if (initializer_type != TYPE_ERROR && initializer_type != type)
            add_diagnostic(analysis, "SEM003",
                           "Initializer type must match the declared variable type.",
                           initializer);
    }
    add_annotation(analysis, node, TYPE_ERROR, -1, target_symbol_id);
    return !analysis->failed;
}

static int analyze_assignment(Analysis *analysis, const CvAst *node)
{
    const Symbol *target = resolve_name(
        analysis, node->as.assignment.name, node);
    int target_symbol_id = target ? target->symbol_id : -1;
    DataType value_type = infer_expression(analysis, node->as.assignment.value);
    if (target && value_type != TYPE_ERROR && target->data_type != value_type)
        add_diagnostic(analysis, "SEM004",
                       "Assignment value type must match the variable type.", node);
    add_annotation(analysis, node, TYPE_ERROR, -1, target_symbol_id);
    return !analysis->failed;
}

static int check_condition(Analysis *analysis, const CvAst *condition,
                           const CvAst *owner)
{
    DataType type = infer_expression(analysis, condition);
    if (type != TYPE_ERROR && type != TYPE_BOOL)
        add_diagnostic(analysis, "SEM008",
                       "Condition expression must have type bool.", owner);
    return !analysis->failed;
}

static int analyze_for(Analysis *analysis, const CvAst *node)
{
    int previous_scope_id = analysis->current_scope_id;
    if (!enter_scope(analysis, node, &previous_scope_id))
        return !analysis->failed;

    const CvAst *initializer = node->as.for_statement.initializer;
    if (initializer && initializer->kind == CV_AST_DECLARE)
        analyze_declaration(analysis, initializer);
    else if (initializer && initializer->kind == CV_AST_ASSIGN)
        analyze_assignment(analysis, initializer);
    else if (initializer)
        add_diagnostic(analysis, "SEM009",
                       "For-loop initializer must be a declaration or assignment.",
                       initializer);

    if (!analysis->failed && node->as.for_statement.condition)
        check_condition(analysis, node->as.for_statement.condition, node);
    const CvAst *update = node->as.for_statement.update;
    if (!analysis->failed && update && update->kind == CV_AST_ASSIGN)
        analyze_assignment(analysis, update);
    else if (!analysis->failed && update)
        add_diagnostic(analysis, "SEM009",
                       "For-loop update must be an assignment.", update);
    if (!analysis->failed && node->as.for_statement.body)
        analyze_statement(analysis, node->as.for_statement.body);

    leave_scope(analysis, previous_scope_id);
    return !analysis->failed;
}

static int analyze_statement(Analysis *analysis, const CvAst *node)
{
    if (!node)
        return 1;
    switch (node->kind) {
    case CV_AST_BLOCK:
        return analyze_block(analysis, node, 1);
    case CV_AST_DECLARE:
        return analyze_declaration(analysis, node);
    case CV_AST_ASSIGN:
        return analyze_assignment(analysis, node);
    case CV_AST_IF:
        check_condition(analysis, node->as.conditional.condition, node);
        if (!analysis->failed && node->as.conditional.then_branch)
            analyze_statement(analysis, node->as.conditional.then_branch);
        if (!analysis->failed && node->as.conditional.else_branch)
            analyze_statement(analysis, node->as.conditional.else_branch);
        return !analysis->failed;
    case CV_AST_WHILE:
        check_condition(analysis, node->as.loop.condition, node);
        if (!analysis->failed && node->as.loop.body)
            analyze_statement(analysis, node->as.loop.body);
        return !analysis->failed;
    case CV_AST_FOR:
        return analyze_for(analysis, node);
    case CV_AST_OUTPUT:
        for (const CvAst *item = node->as.output.items;
             item && !analysis->failed; item = item->next)
            if (item->kind != CV_AST_TEXT)
                infer_expression(analysis, item);
        return !analysis->failed;
    case CV_AST_INPUT:
        for (const CvAst *target = node->as.input.targets;
             target && !analysis->failed; target = target->next)
            infer_expression(analysis, target);
        return !analysis->failed;
    case CV_AST_RETURN:
        if (node->as.return_statement.value)
            infer_expression(analysis, node->as.return_statement.value);
        return !analysis->failed;
    default:
        infer_expression(analysis, node);
        return !analysis->failed;
    }
}

static int copy_table_data(Analysis *analysis)
{
    SemanticResult *result = analysis->result;
    const SymbolTable *table = &analysis->symbols;
    if (table->symbol_count > INT_MAX || table->scope_count > INT_MAX)
        return 0;
    if (table->symbol_count) {
        result->symbols = calloc(table->symbol_count, sizeof *result->symbols);
        if (!result->symbols)
            return 0;
        for (size_t i = 0; i < table->symbol_count; ++i) {
            result->symbols[i] = table->symbols[i];
            result->symbols[i].name = copy_string(table->symbols[i].name);
            if (!result->symbols[i].name)
                return 0;
            ++result->symbol_count;
        }
    }
    if (table->scope_count) {
        result->scopes = malloc(table->scope_count * sizeof *result->scopes);
        if (!result->scopes)
            return 0;
        memcpy(result->scopes, table->scopes,
               table->scope_count * sizeof *result->scopes);
        result->scope_count = (int)table->scope_count;
    }
    return 1;
}

SemanticResult *semantic_analyze(const CvAst *root)
{
    if (!root || root->kind != CV_AST_PROGRAM ||
        !root->as.program.body || root->as.program.body->kind != CV_AST_BLOCK)
        return NULL;
    SemanticResult *result = calloc(1, sizeof *result);
    if (!result)
        return NULL;
    result->success = 1;

    Analysis analysis;
    memset(&analysis, 0, sizeof analysis);
    analysis.result = result;
    analysis.current_scope_id = 0;
    analysis.next_scope_id = 1;
    if (symbol_table_init(&analysis.symbols) != SYMBOL_TABLE_OK) {
        semantic_result_dispose(result);
        return NULL;
    }
    analyze_block(&analysis, root->as.program.body, 0);
    if (!analysis.failed && !copy_table_data(&analysis))
        analysis.failed = 1;
    symbol_table_dispose(&analysis.symbols);
    if (analysis.failed) {
        semantic_result_dispose(result);
        return NULL;
    }
    result->success = result->diagnostic_count == 0;
    return result;
}

void semantic_result_dispose(SemanticResult *result)
{
    if (!result)
        return;
    for (int i = 0; i < result->symbol_count; ++i)
        free(result->symbols[i].name);
    for (int i = 0; i < result->diagnostic_count; ++i) {
        free(result->diagnostics[i].code);
        free(result->diagnostics[i].message);
    }
    free(result->symbols);
    free(result->scopes);
    free(result->annotations);
    free(result->diagnostics);
    free(result);
}

const SemanticAnnotation *semantic_get_annotation(
    const SemanticResult *result, const CvAst *node)
{
    if (!result || !node)
        return NULL;
    for (int i = 0; i < result->annotation_count; ++i)
        if (result->annotations[i].node == node)
            return &result->annotations[i];
    return NULL;
}

const Symbol *semantic_get_symbol(const SemanticResult *result, int symbol_id)
{
    if (!result || symbol_id < 0)
        return NULL;
    for (int i = 0; i < result->symbol_count; ++i)
        if (result->symbols[i].symbol_id == symbol_id)
            return &result->symbols[i];
    return NULL;
}
