#include "symbol_table.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_global_and_multiple_symbols(void)
{
    SymbolTable table;
    assert(symbol_table_init(&table) == SYMBOL_TABLE_OK);

    const Scope *global = symbol_table_get_scope(&table, 0);
    assert(global && global->scope_id == 0 && global->parent_scope_id == -1);
    assert(global->depth == 0);

    const Symbol *first = NULL;
    const Symbol *second = NULL;
    assert(symbol_table_insert(&table, 0, "count", TYPE_INT, 1, &first)
           == SYMBOL_TABLE_OK);
    assert(symbol_table_insert(&table, 0, "ratio", TYPE_FLOAT, 2, &second)
           == SYMBOL_TABLE_OK);
    assert(first && second && first->symbol_id != second->symbol_id);
    assert(first->scope_id == 0 && first->declaration_line == 1);
    assert(first->data_type == TYPE_INT && second->data_type == TYPE_FLOAT);
    assert(strcmp(first->name, "count") == 0);
    puts("PASS global insertion, symbol metadata, and unique IDs");
    symbol_table_dispose(&table);
}

static void test_duplicate_and_owned_name(void)
{
    SymbolTable table;
    assert(symbol_table_init(&table) == SYMBOL_TABLE_OK);

    char caller_name[] = "value";
    const Symbol *inserted = NULL;
    assert(symbol_table_insert(&table, 0, caller_name, TYPE_BOOL, 3, &inserted)
           == SYMBOL_TABLE_OK);
    caller_name[0] = 'X';
    assert(strcmp(inserted->name, "value") == 0);

    const Symbol *duplicate = NULL;
    assert(symbol_table_insert(&table, 0, "value", TYPE_INT, 4, &duplicate)
           == SYMBOL_TABLE_DUPLICATE);
    assert(duplicate == NULL);
    puts("PASS same-scope duplicate rejection and independent name ownership");
    symbol_table_dispose(&table);
}

static void test_scope_lookup_and_shadowing(void)
{
    SymbolTable table;
    assert(symbol_table_init(&table) == SYMBOL_TABLE_OK);
    assert(symbol_table_add_scope(&table, 1, 0, 1) == SYMBOL_TABLE_OK);
    assert(symbol_table_add_scope(&table, 2, 1, 2) == SYMBOL_TABLE_OK);

    const Symbol *global = NULL;
    const Symbol *outer = NULL;
    assert(symbol_table_insert(&table, 0, "shared", TYPE_INT, 1, &global)
           == SYMBOL_TABLE_OK);
    assert(symbol_table_insert(&table, 1, "shared", TYPE_FLOAT, 2, &outer)
           == SYMBOL_TABLE_OK);

    assert(symbol_table_lookup_current(&table, 0, "shared") == global);
    assert(symbol_table_lookup_current(&table, 1, "shared") == outer);
    assert(symbol_table_lookup_current(&table, 2, "shared") == NULL);
    assert(symbol_table_lookup_visible(&table, 2, "shared") == outer);
    assert(symbol_table_lookup_visible(&table, 0, "shared") == global);
    assert(symbol_table_lookup_visible(&table, 2, "missing") == NULL);

    const Symbol *inner = NULL;
    assert(symbol_table_insert(&table, 2, "shared", TYPE_BOOL, 3, &inner)
           == SYMBOL_TABLE_OK);
    assert(inner->symbol_id != outer->symbol_id);
    assert(symbol_table_lookup_visible(&table, 2, "shared") == inner);
    assert(symbol_table_lookup_visible(&table, 1, "shared") == outer);
    puts("PASS current and parent lookup, shadowing, and unknown lookup");
    symbol_table_dispose(&table);
}

static void test_invalid_scope_and_arguments(void)
{
    SymbolTable table;
    assert(symbol_table_init(&table) == SYMBOL_TABLE_OK);
    assert(symbol_table_add_scope(&table, 4, 3, 1)
           == SYMBOL_TABLE_INVALID_ARGUMENT);
    assert(symbol_table_add_scope(&table, 1, 0, 1) == SYMBOL_TABLE_OK);
    assert(symbol_table_add_scope(&table, 1, 0, 1) == SYMBOL_TABLE_DUPLICATE);
    assert(symbol_table_insert(&table, 9, "x", TYPE_INT, 1, NULL)
           == SYMBOL_TABLE_INVALID_ARGUMENT);
    assert(symbol_table_insert(&table, 0, "", TYPE_INT, 1, NULL)
           == SYMBOL_TABLE_INVALID_ARGUMENT);
    symbol_table_dispose(&table);
    symbol_table_dispose(&table);
    puts("PASS invalid scope checks and safe repeated disposal");
}

int main(void)
{
    test_global_and_multiple_symbols();
    test_duplicate_and_owned_name();
    test_scope_lookup_and_shadowing();
    test_invalid_scope_and_arguments();
    return 0;
}