#include "symbol_table.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static void *grow_array(void *items, size_t *capacity, size_t item_size)
{
    size_t new_capacity = *capacity ? *capacity : 4;
    if (*capacity) {
        if (*capacity > SIZE_MAX / 2)
            return NULL;
        new_capacity = *capacity * 2;
    }
    if (item_size && new_capacity > SIZE_MAX / item_size)
        return NULL;

    void *grown = realloc(items, new_capacity * item_size);
    if (!grown)
        return NULL;

    *capacity = new_capacity;
    return grown;
}

static char *copy_name(const char *name)
{
    size_t length = strlen(name);
    if (length == SIZE_MAX)
        return NULL;

    char *copy = malloc(length + 1);
    if (!copy)
        return NULL;
    memcpy(copy, name, length + 1);
    return copy;
}

const Scope *symbol_table_get_scope(const SymbolTable *table, int scope_id)
{
    if (!table || scope_id < 0)
        return NULL;

    for (size_t i = 0; i < table->scope_count; ++i) {
        if (table->scopes[i].scope_id == scope_id)
            return &table->scopes[i];
    }
    return NULL;
}

SymbolTableStatus symbol_table_init(SymbolTable *table)
{
    if (!table)
        return SYMBOL_TABLE_INVALID_ARGUMENT;

    memset(table, 0, sizeof *table);
    Scope *scopes = grow_array(NULL, &table->scope_capacity, sizeof *scopes);
    if (!scopes)
        return SYMBOL_TABLE_OUT_OF_MEMORY;

    table->scopes = scopes;
    table->scopes[0] = (Scope){0, -1, 0};
    table->scope_count = 1;
    table->next_symbol_id = 1;
    return SYMBOL_TABLE_OK;
}

void symbol_table_dispose(SymbolTable *table)
{
    if (!table)
        return;

    for (size_t i = 0; i < table->symbol_count; ++i)
        free(table->symbols[i].name);
    free(table->symbols);
    free(table->scopes);
    memset(table, 0, sizeof *table);
}

SymbolTableStatus symbol_table_add_scope(
    SymbolTable *table, int scope_id, int parent_scope_id, int depth)
{
    if (!table || scope_id <= 0 || parent_scope_id < 0 || depth <= 0)
        return SYMBOL_TABLE_INVALID_ARGUMENT;
    if (symbol_table_get_scope(table, scope_id))
        return SYMBOL_TABLE_DUPLICATE;

    const Scope *parent = symbol_table_get_scope(table, parent_scope_id);
    if (!parent || parent->depth == INT_MAX || depth != parent->depth + 1)
        return SYMBOL_TABLE_INVALID_ARGUMENT;
    if (table->scope_count == table->scope_capacity) {
        Scope *scopes = grow_array(table->scopes, &table->scope_capacity,
                                   sizeof *scopes);
        if (!scopes)
            return SYMBOL_TABLE_OUT_OF_MEMORY;
        table->scopes = scopes;
    }

    table->scopes[table->scope_count++] =
        (Scope){scope_id, parent_scope_id, depth};
    return SYMBOL_TABLE_OK;
}

const Symbol *symbol_table_lookup_current(
    const SymbolTable *table, int scope_id, const char *name)
{
    if (!table || !name || !symbol_table_get_scope(table, scope_id))
        return NULL;

    for (size_t i = 0; i < table->symbol_count; ++i) {
        const Symbol *symbol = &table->symbols[i];
        if (symbol->scope_id == scope_id && strcmp(symbol->name, name) == 0)
            return symbol;
    }
    return NULL;
}

const Symbol *symbol_table_lookup_visible(
    const SymbolTable *table, int scope_id, const char *name)
{
    if (!table || !name)
        return NULL;

    int current_id = scope_id;
    for (size_t visited = 0; visited < table->scope_count; ++visited) {
        const Scope *scope = symbol_table_get_scope(table, current_id);
        if (!scope)
            return NULL;

        const Symbol *symbol =
            symbol_table_lookup_current(table, current_id, name);
        if (symbol)
            return symbol;
        if (scope->scope_id == 0)
            return NULL;
        current_id = scope->parent_scope_id;
    }
    return NULL;
}

SymbolTableStatus symbol_table_insert(
    SymbolTable *table, int scope_id, const char *name, DataType data_type,
    int declaration_line, const Symbol **inserted_symbol)
{
    if (inserted_symbol)
        *inserted_symbol = NULL;
    if (!table || !name || name[0] == '\0' || scope_id < 0 ||
        declaration_line < 1 || data_type < TYPE_INT || data_type > TYPE_BOOL ||
        !symbol_table_get_scope(table, scope_id))
        return SYMBOL_TABLE_INVALID_ARGUMENT;
    if (symbol_table_lookup_current(table, scope_id, name))
        return SYMBOL_TABLE_DUPLICATE;
    if (table->next_symbol_id <= 0)
        return SYMBOL_TABLE_ID_EXHAUSTED;

    if (table->symbol_count == table->symbol_capacity) {
        Symbol *symbols = grow_array(table->symbols, &table->symbol_capacity,
                                     sizeof *symbols);
        if (!symbols)
            return SYMBOL_TABLE_OUT_OF_MEMORY;
        table->symbols = symbols;
    }

    char *owned_name = copy_name(name);
    if (!owned_name)
        return SYMBOL_TABLE_OUT_OF_MEMORY;

    int symbol_id = table->next_symbol_id;
    table->symbols[table->symbol_count] = (Symbol){
        symbol_id, owned_name, data_type, scope_id, declaration_line
    };
    ++table->symbol_count;
    table->next_symbol_id = symbol_id == INT_MAX ? 0 : symbol_id + 1;

    if (inserted_symbol)
        *inserted_symbol = &table->symbols[table->symbol_count - 1];
    return SYMBOL_TABLE_OK;
}