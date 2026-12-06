#ifndef CODEVERSE_SYMBOL_TABLE_H
#define CODEVERSE_SYMBOL_TABLE_H

#include "semantic.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    Symbol *symbols;
    size_t symbol_count;
    size_t symbol_capacity;
    Scope *scopes;
    size_t scope_count;
    size_t scope_capacity;
    int next_symbol_id;
} SymbolTable;

typedef enum {
    SYMBOL_TABLE_OK,
    SYMBOL_TABLE_DUPLICATE,
    SYMBOL_TABLE_INVALID_ARGUMENT,
    SYMBOL_TABLE_OUT_OF_MEMORY,
    SYMBOL_TABLE_ID_EXHAUSTED
} SymbolTableStatus;

/* Initialize a fresh table with global scope ID 0. */
SymbolTableStatus symbol_table_init(SymbolTable *table);

/* Free every owned name and array, then reset the table. */
void symbol_table_dispose(SymbolTable *table);

/*
 * Register scope metadata for lookup. The parent must already exist and depth
 * must be parent depth + 1. This does not manage an active scope stack.
 */
SymbolTableStatus symbol_table_add_scope(
    SymbolTable *table, int scope_id, int parent_scope_id, int depth);

/* Insert into scope_id; the table copies name and assigns a unique positive ID. */
SymbolTableStatus symbol_table_insert(
    SymbolTable *table, int scope_id, const char *name, DataType data_type,
    int declaration_line, const Symbol **inserted_symbol);

/* Returned symbol pointers remain valid until the next insertion or disposal. */
const Symbol *symbol_table_lookup_current(
    const SymbolTable *table, int scope_id, const char *name);
const Symbol *symbol_table_lookup_visible(
    const SymbolTable *table, int scope_id, const char *name);
const Scope *symbol_table_get_scope(const SymbolTable *table, int scope_id);

#ifdef __cplusplus
}
#endif

#endif