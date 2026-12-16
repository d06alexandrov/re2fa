// SPDX-FileCopyrightText: 2026 Dmitriy Alexandrov <d.alexandrov@dalogik.com>
// SPDX-License-Identifier: GPL-3.0-only

/**
 * Declaration of nondeterministic finite automaton.
 *
 * @addtogroup nfa nfa
 * @{
 */

#ifndef REFA_NFA_H
#define REFA_NFA_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief Structure that represents Non-deterministic Finite-state Automaton.
 */
struct nfa;

/**
 * @brief Allocate memory for the NFA structure.
 *
 * Allocates memory for the NFA structure and initializes its fields.
 *
 * @return Pointer to the allocated NFA structure, or NULL if allocation fails.
 */
struct nfa *nfa_alloc(void);

/**
 * @brief Free memory allocated for the NFA structure.
 *
 * @param nfa Pointer to the NFA structure to be freed.
 */
void nfa_free(struct nfa *nfa);

/**
 * @brief Set the comment of the NFA.
 *
 * Comment is an arbitrary data, mainly used for storing the original regular
 * expression. The data is copied.
 *
 * @param nfa     pointer to the nfa structure
 * @param comment data to be copied (may be NULL if size is 0)
 * @param size    size of the data in bytes
 * @return        0 on success
 */
int nfa_set_comment(struct nfa *nfa, const char *comment, size_t size);

/**
 * @brief Get the comment of the NFA.
 *
 * Returned pointer must not be used after NFA changes.
 *
 * @param nfa  pointer to the nfa structure
 * @param size if not NULL then it will be set to the size of the comment
 * @return     pointer to the comment data (NULL if there is no comment)
 */
const char *nfa_get_comment(const struct nfa *nfa, size_t *size);

/**
 * @brief Get the total number of NFA's states.
 *
 * Returns total number of NFA's states.
 *
 * @param nfa	pointer to the nfa structure
 * @return	total number of states
 */
size_t nfa_state_count(const struct nfa *nfa);

/**
 * @brief Get the index of the initial state.
 *
 * Returns index of the initial state.
 *
 * @param nfa	pointer to the nfa structure
 * @return	index of the initial state
 */
size_t nfa_get_initial_state(const struct nfa *nfa);

/**
 * @brief Set the index of the initial state.
 *
 * Sets index of the initial state.
 *
 * @param nfa	pointer to the nfa structure
 * @param index	new initial state's index
 * @return	0 on success
 */
int nfa_set_initial_state(struct nfa *nfa, size_t index);

/**
 * @brief Rebuild the NFA by removing unreachable states and lambda-transitions.
 *
 * Removes unreachable states and lambda-transitions.
 *
 * @param nfa	pointer to the nfa structure
 * @return	0 on success
 */
int nfa_rebuild(struct nfa *nfa);

/**
 * @brief Join two NFAs into one.
 *
 * Joins two NFA - dst and src (dst|src) and saves the result to dst.
 *
 * @param dst	pointer to the nfa structure where result will be stored
 * @param src	pointer to the nfa structure that will be joined to the dst
 * @return	0 on success
 */
int nfa_join(struct nfa *dst, const struct nfa *src);

/**
 * @brief Add a new state to the NFA.
 *
 * Adds new empty state to the NFA and returns the newly created state's index.
 *
 * @param nfa	pointer to the nfa structure
 * @param index	place where new index will be saved if not NULL
 * @return	0 on success
 */
int nfa_add_node(struct nfa *nfa, size_t *index);

/**
 * @brief Add multiple new states to the NFA.
 *
 * Adds multiple new empty states to the NFA and returns index of the first
 * newly created state.
 *
 * @param nfa	pointer to the nfa structure
 * @param cnt	how many states must be added
 * @param index	place where new index will be saved if not NULL
 * @return	0 on success
 */
int nfa_add_node_n(struct nfa *nfa, size_t cnt, size_t *index);

/**
 * @brief Check if the state is marked as final.
 *
 * Checks if the state with provided index is marked as final.
 *
 * @param nfa	pointer to the nfa structure
 * @param state	index of the NFA's state
 * @return	1 if the state with provided index is final
 */
int nfa_state_is_final(const struct nfa *nfa, size_t state);

/**
 * @brief Mark or unmark a state as final.
 *
 * Marks the state with provided index as final or remove this mark.
 *
 * @param nfa	pointer to the nfa structure
 * @param state	index of the NFA's state
 * @param final	0 to clear 'final' mark and 1 to set
 * @return	0 on success
 */
int nfa_state_set_final(struct nfa *nfa, size_t state, int final);

/**
 * @brief Add lambda-transition to NFA.
 *
 * Adds lambda-transition between two states.
 *
 * @param nfa	pointer to the nfa structure where transition will be added
 * @param from	left state's index
 * @param to	right state's index
 * @return	0 on success
 */
int nfa_add_lambda_trans(struct nfa *nfa, size_t from, size_t to);

/**
 * @brief Get lambda-transitions from a state.
 *
 * Returns total number of lambda-transitions and list of pointed states
 * from a given state. List of states must not be used after NFA changes.
 *
 * @param nfa	pointer to the nfa structure
 * @param from	left state's index
 * @param trans	if not NULL then it will point to the list of states
 * @return	0 on success
 */
size_t nfa_get_lambda_trans(const struct nfa *nfa, size_t from, size_t **trans);

/**
 * @brief Add transition to NFA.
 *
 * Adds transition between two states.
 *
 * @param nfa	pointer to the nfa structure where transition will be added
 * @param from	left state's index
 * @param mark	label of transition
 * @param to	right state's index
 * @return	0 on success
 */
int nfa_add_trans(struct nfa *nfa, size_t from, unsigned char mark, size_t to);

/**
 * @brief Get transitions from a state by a given mark.
 *
 * Returns total number of transitions and list of pointed states
 * from a given state by a given mark. List of states must not be used
 * after NFA changes.
 *
 * @param nfa	pointer to the nfa structure
 * @param from	left state's index
 * @param mark	label of transition
 * @param trans	if not NULL then it will point to the list of states
 * @return	0 on success
 */
size_t nfa_get_trans(const struct nfa *nfa, size_t from, unsigned char mark, size_t **trans);

/**
 * @brief Remove transition from NFA.
 *
 * Removes transition between two states.
 *
 * @param nfa	pointer to the nfa from where transitions will be removed
 * @param from	left state's index
 * @param mark	label of transition
 * @param to	right state's index
 * @return	0 on success
 */
int nfa_remove_trans(struct nfa *nfa, size_t from, unsigned char mark, size_t to);

/**
 * @brief Remove all transitions from a state.
 *
 * Removes all transitions from the state.
 *
 * @param nfa	pointer to the nfa from where transitions will be removed
 * @param from	left state's index
 * @return	0 on success
 */
int nfa_remove_trans_all(struct nfa *nfa, size_t from);

/**
 * @brief Copy all outgoing transitions from one state to another.
 *
 * @p to state will have all outgoing transitions from @p from state added to it.
 *
 * @param nfa	pointer to the nfa with corresponding states
 * @param to	state where transitions will be copied
 * @param from	state which transitions will be copied
 * @return	0 on success
 */
int nfa_copy_trans(struct nfa *nfa, size_t to, size_t from);

/**
 * @brief Remove all lambda-transitions from NFA but keep accepted regular language.
 *
 * @param nfa	pointer to the nfa from where lambda-transitions will be removed
 * @return	0 on success
 */
int nfa_remove_lambda(struct nfa *nfa);

#endif /** REFA_NFA_H @} */
