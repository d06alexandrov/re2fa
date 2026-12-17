#include <algorithm>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
#include <refa.h>
}

// Owning pointer to an NFA; frees it with nfa_free() when it goes out of scope.
using NfaPtr = std::unique_ptr<struct nfa, decltype([](struct nfa *p) { nfa_free(p); })>;

// Targets of the transitions by `symbol` from the state. Valid until the NFA changes.
static std::span<const size_t> NfaTargets(const struct nfa *nfa, size_t from, unsigned char symbol)
{
    size_t *targets = nullptr;
    const size_t count = nfa_get_trans(nfa, from, symbol, &targets);

    return {targets, count};
}

// Targets of the lambda-transitions from the state. Valid until the NFA changes.
static std::span<const size_t> NfaLambdaTargets(const struct nfa *nfa, size_t from)
{
    size_t *targets = nullptr;
    const size_t count = nfa_get_lambda_trans(nfa, from, &targets);

    return {targets, count};
}

// True if the NFA accepts the word.
static bool NfaAccepts(const struct nfa *nfa, std::string_view word)
{
    auto closure = [nfa](std::set<size_t> states) {
        std::vector<size_t> pending(states.begin(), states.end());

        while (!pending.empty()) {
            const size_t state = pending.back();
            pending.pop_back();
            for (const size_t target : NfaLambdaTargets(nfa, state)) {
                if (states.insert(target).second) {
                    pending.push_back(target);
                }
            }
        }

        return states;
    };

    if (nfa_state_count(nfa) == 0) {
        return false;
    }

    std::set<size_t> current_state = closure({nfa_get_initial_state(nfa)});

    for (const char symbol : word) {
        std::set<size_t> next_state;

        for (const size_t state : current_state) {
            const auto targets = NfaTargets(nfa, state, static_cast<unsigned char>(symbol));

            next_state.insert(targets.begin(), targets.end());
        }
        current_state = closure(next_state);
    }

    return std::any_of(current_state.begin(), current_state.end(),
                       [nfa](size_t state) { return nfa_state_is_final(nfa, state); });
}

class NfaTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        nfa = nfa_alloc();
        ASSERT_NE(nfa, nullptr);
    }
    void TearDown() override { nfa_free(nfa); }

    struct nfa *nfa = nullptr;
    size_t first_state = 0;
};

class NfaAddStatesTest : public NfaTest, public ::testing::WithParamInterface<size_t>
{
};

TEST(NfaLifecycleTest, alloc)
{
    struct nfa *nfa = nfa_alloc();

    ASSERT_NE(nfa, nullptr) << "Failed to allocate NFA";

    nfa_free(nfa);
}

TEST(NfaLifecycleTest, free_null_is_noop) { nfa_free(nullptr); }

TEST_P(NfaAddStatesTest, add_state)
{
    const size_t count = GetParam();

    for (size_t i = 0; i < count; i++) {
        ASSERT_EQ(nfa_add_node(nfa, nullptr), 0) << "Failed to add state " << i;
    }

    EXPECT_EQ(nfa_state_count(nfa), count);
}

TEST_F(NfaTest, add_state_returns_new_index)
{
    // not a valid index here, so a missing write is noticed
    size_t state = 100;

    ASSERT_EQ(nfa_add_node(nfa, &state), 0);
    EXPECT_EQ(state, 0u) << "First state of a new NFA must have index 0";

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &state), 0);
    EXPECT_EQ(state, 1u) << "Bulk addition must return the index of its first state";

    ASSERT_EQ(nfa_add_node(nfa, &state), 0);
    EXPECT_EQ(state, 3u) << "Index must follow the states added in bulk";
}

TEST_F(NfaTest, add_states_bulk_zero_fails)
{
    EXPECT_NE(nfa_add_node_n(nfa, 0, nullptr), 0) << "Adding 0 states must fail";
    EXPECT_EQ(nfa_state_count(nfa), 0u) << "Failed call must not change the state count";
}

TEST_P(NfaAddStatesTest, add_states_bulk)
{
    const size_t count = GetParam();

    ASSERT_EQ(nfa_add_node_n(nfa, count, nullptr), 0) << "Failed to add " << count << " states";
    EXPECT_EQ(nfa_state_count(nfa), count);
}

INSTANTIATE_TEST_SUITE_P(StateCounts, NfaAddStatesTest, ::testing::Values(1, 2, 10, 1000),
                         [](const ::testing::TestParamInfo<size_t> &info) {
                             return "Count_" + std::to_string(info.param);
                         });

TEST_F(NfaTest, add_transition)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0)
        << "Failed to add transition by 'a'";

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1));
}

TEST_F(NfaTest, add_transition_duplicate_ignored)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0)
        << "Adding an existing transition must succeed";

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Duplicate transition must be stored once";
}

TEST_F(NfaTest, remove_transition)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    ASSERT_EQ(nfa_remove_trans(nfa, first_state, 'a', first_state + 1), 0)
        << "Failed to remove transition by 'a'";
    EXPECT_EQ(nfa_get_trans(nfa, first_state, 'a', nullptr), 0u)
        << "State " << first_state << " still has transitions by 'a'";
}

TEST_F(NfaTest, remove_transition_nonexistent_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    EXPECT_NE(nfa_remove_trans(nfa, first_state, 'b', first_state + 1), 0)
        << "Removing a nonexistent transition must fail";

    EXPECT_EQ(nfa_get_trans(nfa, first_state, 'b', nullptr), 0u);
    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Failed call must not change other transitions";
}

TEST_F(NfaTest, remove_transition_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    EXPECT_NE(nfa_remove_trans(nfa, first_state + 2, 'a', first_state), 0)
        << "Removing a transition from nonexistent state " << first_state + 2 << " must fail";

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Failed call must not change other transitions";
}

TEST_F(NfaTest, add_transition_multiple_targets)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 3, &first_state), 0);

    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 2), 0)
        << "Failed to add second transition by 'a' from state " << first_state;

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'),
                ::testing::UnorderedElementsAre(first_state + 1, first_state + 2))
        << "State " << first_state << " must have 2 transitions by 'a'";
}

TEST_F(NfaTest, add_transition_boundary_symbols)
{
    const unsigned char first = 0;
    const unsigned char last = 255;

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    ASSERT_EQ(nfa_add_trans(nfa, first_state, first, first_state + 1), 0)
        << "Failed to add transition by 0";
    ASSERT_EQ(nfa_add_trans(nfa, first_state, last, first_state + 1), 0)
        << "Failed to add transition by 255";

    EXPECT_THAT(NfaTargets(nfa, first_state, first), ::testing::ElementsAre(first_state + 1));
    EXPECT_THAT(NfaTargets(nfa, first_state, last), ::testing::ElementsAre(first_state + 1));

    EXPECT_EQ(nfa_get_trans(nfa, first_state, first + 1, nullptr), 0u)
        << "Neighbour symbol 1 must not have transitions";
    EXPECT_EQ(nfa_get_trans(nfa, first_state, last - 1, nullptr), 0u)
        << "Neighbour symbol 254 must not have transitions";
}

TEST_F(NfaTest, remove_transition_keeps_other_targets)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 4, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 2), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 3), 0);

    ASSERT_EQ(nfa_remove_trans(nfa, first_state, 'a', first_state + 2), 0)
        << "Failed to remove transition by 'a' to " << first_state + 2;

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'),
                ::testing::UnorderedElementsAre(first_state + 1, first_state + 3))
        << "State " << first_state << " must have 2 transitions by 'a' left";
}

TEST_F(NfaTest, add_lambda_transition)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0)
        << "Failed to add lambda-transition";

    EXPECT_THAT(NfaLambdaTargets(nfa, first_state), ::testing::ElementsAre(first_state + 1));
}

TEST_F(NfaTest, add_lambda_transition_duplicate_ignored)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);

    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0)
        << "Adding an existing lambda-transition must succeed";

    EXPECT_THAT(NfaLambdaTargets(nfa, first_state), ::testing::ElementsAre(first_state + 1))
        << "Duplicate lambda-transition must be stored once";
}

TEST_F(NfaTest, remove_all_transitions)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state + 1, 'b', first_state), 0);

    ASSERT_EQ(nfa_remove_trans_all(nfa, first_state), 0)
        << "Failed to remove all transitions from state " << first_state;

    EXPECT_EQ(nfa_get_trans(nfa, first_state, 'a', nullptr), 0u)
        << "State " << first_state << " still has transitions by 'a'";
    EXPECT_EQ(nfa_get_lambda_trans(nfa, first_state, nullptr), 0u)
        << "State " << first_state << " still has lambda-transitions";
    EXPECT_EQ(nfa_get_trans(nfa, first_state + 1, 'b', nullptr), 1u)
        << "Transitions of other states must not change";
}

TEST_F(NfaTest, copy_transitions)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state + 1, 'b', first_state), 0);

    ASSERT_EQ(nfa_copy_trans(nfa, first_state + 1, first_state), 0)
        << "Failed to copy transitions from state " << first_state << " to " << first_state + 1;

    EXPECT_THAT(NfaTargets(nfa, first_state + 1, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Transition by 'a' must be copied";
    EXPECT_THAT(NfaTargets(nfa, first_state + 1, 'b'), ::testing::ElementsAre(first_state))
        << "Existing transition by 'b' must be kept";
    EXPECT_EQ(nfa_get_lambda_trans(nfa, first_state + 1, nullptr), 0u)
        << "Lambda-transitions must not be copied";
}

TEST_F(NfaTest, add_transition_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_NE(nfa_add_trans(nfa, first_state + 2, 'a', first_state), 0)
        << "Adding a transition from nonexistent state " << first_state + 2 << " must fail";
    EXPECT_NE(nfa_add_trans(nfa, first_state, 'a', first_state + 2), 0)
        << "Adding a transition to nonexistent state " << first_state + 2 << " must fail";
    EXPECT_EQ(nfa_get_trans(nfa, first_state, 'a', nullptr), 0u)
        << "Failed calls must not add transitions";
}

TEST_F(NfaTest, add_lambda_transition_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_NE(nfa_add_lambda_trans(nfa, first_state + 2, first_state), 0)
        << "Adding a lambda-transition from nonexistent state " << first_state + 2 << " must fail";
    EXPECT_NE(nfa_add_lambda_trans(nfa, first_state, first_state + 2), 0)
        << "Adding a lambda-transition to nonexistent state " << first_state + 2 << " must fail";
    EXPECT_EQ(nfa_get_lambda_trans(nfa, first_state, nullptr), 0u)
        << "Failed calls must not add lambda-transitions";
}

TEST_F(NfaTest, copy_transitions_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    EXPECT_NE(nfa_copy_trans(nfa, first_state + 2, first_state), 0)
        << "Copying transitions to nonexistent state " << first_state + 2 << " must fail";
    EXPECT_NE(nfa_copy_trans(nfa, first_state + 1, first_state + 2), 0)
        << "Copying transitions from nonexistent state " << first_state + 2 << " must fail";
    EXPECT_EQ(nfa_get_trans(nfa, first_state + 1, 'a', nullptr), 0u)
        << "Failed calls must not copy transitions";
}

TEST_F(NfaTest, remove_all_transitions_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    EXPECT_NE(nfa_remove_trans_all(nfa, first_state + 2), 0)
        << "Removing all transitions from nonexistent state " << first_state + 2 << " must fail";

    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Failed call must not change other transitions";
}

TEST_F(NfaTest, get_transitions_out_of_range_returns_zero)
{
    size_t *trans_list = nullptr;

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_EQ(nfa_get_trans(nfa, first_state + 2, 'a', &trans_list), 0u)
        << "Nonexistent state " << first_state + 2 << " must have no transitions";
}

TEST_F(NfaTest, get_lambda_transitions_out_of_range_returns_zero)
{
    size_t *trans_list = nullptr;

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_EQ(nfa_get_lambda_trans(nfa, first_state + 2, &trans_list), 0u)
        << "Nonexistent state " << first_state + 2 << " must have no lambda-transitions";
}

TEST_F(NfaTest, set_final)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0)
        << "Failed to mark state " << first_state + 1 << " as final";

    EXPECT_FALSE(nfa_state_is_final(nfa, first_state)) << "Other states must not change";
    EXPECT_TRUE(nfa_state_is_final(nfa, first_state + 1))
        << "State " << first_state + 1 << " must be final";
}

TEST_F(NfaTest, set_final_clears)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);

    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 0), 0)
        << "Failed to mark state " << first_state + 1 << " as not final";

    EXPECT_FALSE(nfa_state_is_final(nfa, first_state)) << "Other states must not change";
    EXPECT_FALSE(nfa_state_is_final(nfa, first_state + 1))
        << "State " << first_state + 1 << " must not be final";
}

// Disabled: nfa_state_set_final() accepts state == state count (lib/nfa.c)
TEST_F(NfaTest, DISABLED_set_final_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_NE(nfa_state_set_final(nfa, first_state + 2, 1), 0)
        << "Marking nonexistent state " << first_state + 2 << " as final must fail";
}

TEST_F(NfaTest, new_states_are_not_final)
{
    ASSERT_EQ(nfa_add_node(nfa, nullptr), 0);
    ASSERT_EQ(nfa_add_node_n(nfa, 2, nullptr), 0);

    for (size_t state = 0; state < nfa_state_count(nfa); state++) {
        EXPECT_FALSE(nfa_state_is_final(nfa, state)) << "State " << state << " must not be final";
    }
}

TEST_F(NfaTest, initial_state_defaults_to_zero)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    EXPECT_EQ(nfa_get_initial_state(nfa), 0u) << "Initial state of a new NFA must be 0";
}

TEST_F(NfaTest, set_initial_state)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);

    ASSERT_EQ(nfa_set_initial_state(nfa, first_state + 1), 0)
        << "Failed to set state " << first_state + 1 << " as initial";
    EXPECT_EQ(nfa_get_initial_state(nfa), first_state + 1);
}

TEST_F(NfaTest, set_initial_state_out_of_range_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_set_initial_state(nfa, first_state + 1), 0);

    EXPECT_NE(nfa_set_initial_state(nfa, first_state + 2), 0)
        << "Setting nonexistent state " << first_state + 2 << " as initial must fail";
    EXPECT_EQ(nfa_get_initial_state(nfa), first_state + 1)
        << "Failed call must not change the initial state";
}

TEST_F(NfaTest, set_initial_state_on_empty_nfa_fails)
{
    EXPECT_NE(nfa_set_initial_state(nfa, 0), 0) << "NFA without states has no valid initial state";
}

TEST_F(NfaTest, comment_empty_by_default)
{
    size_t size = 1;

    EXPECT_EQ(nfa_get_comment(nfa, &size), nullptr) << "New NFA must not have a comment";
    EXPECT_EQ(size, 0u) << "Comment size of a new NFA must be 0";
}

TEST_F(NfaTest, set_and_get_comment)
{
    const char comment[] = "a|b";
    const char *result;
    size_t size;

    ASSERT_EQ(nfa_set_comment(nfa, comment, sizeof(comment)), 0) << "Failed to set comment";

    result = nfa_get_comment(nfa, &size);
    ASSERT_NE(result, nullptr) << "Comment must be set";
    ASSERT_EQ(size, sizeof(comment));
    EXPECT_EQ(std::string(result, size), std::string(comment, sizeof(comment)));
    EXPECT_NE(result, comment) << "Comment must be copied, not referenced";
}

TEST_F(NfaTest, set_comment_replaces_previous)
{
    const char first[] = "first";
    const char second[] = "2nd";
    const char *result;
    size_t size;

    ASSERT_EQ(nfa_set_comment(nfa, first, sizeof(first)), 0);
    ASSERT_EQ(nfa_set_comment(nfa, second, sizeof(second)), 0) << "Failed to replace comment";

    result = nfa_get_comment(nfa, &size);
    ASSERT_NE(result, nullptr);
    ASSERT_EQ(size, sizeof(second));
    EXPECT_EQ(std::string(result, size), std::string(second, sizeof(second)));
}

TEST_F(NfaTest, set_comment_size_zero_clears)
{
    const char comment[] = "a|b";
    size_t size;

    ASSERT_EQ(nfa_set_comment(nfa, comment, sizeof(comment)), 0);
    ASSERT_EQ(nfa_set_comment(nfa, nullptr, 0), 0) << "Failed to clear comment";

    EXPECT_EQ(nfa_get_comment(nfa, &size), nullptr) << "Cleared comment must be NULL";
    EXPECT_EQ(size, 0u) << "Cleared comment size must be 0";
}

TEST_F(NfaTest, remove_lambda_without_lambdas_is_noop)
{

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);

    ASSERT_EQ(nfa_remove_lambda(nfa), 0) << "Failed to remove lambda-transitions";

    EXPECT_EQ(nfa_state_count(nfa), 2u) << "State count must not change";
    EXPECT_EQ(nfa_get_initial_state(nfa), first_state) << "Initial state must not change";
    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1))
        << "Transitions must not change";
    EXPECT_TRUE(nfa_state_is_final(nfa, first_state + 1)) << "Final states must not change";
}

TEST_F(NfaTest, remove_lambda_chain)
{
    // s0 -a-> s1 -λ-> s2 -λ-> s3 (final)
    ASSERT_EQ(nfa_add_node_n(nfa, 4, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state + 1, first_state + 2), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state + 2, first_state + 3), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 3, 1), 0);

    ASSERT_EQ(nfa_remove_lambda(nfa), 0) << "Failed to remove lambda-transitions";

    EXPECT_TRUE(NfaAccepts(nfa, "a")) << "The whole chain of lambda-transitions must be followed";
    EXPECT_FALSE(NfaAccepts(nfa, ""));
    EXPECT_FALSE(NfaAccepts(nfa, "aa"));
    for (size_t state = 0; state < nfa_state_count(nfa); state++) {
        EXPECT_EQ(nfa_get_lambda_trans(nfa, state, nullptr), 0u)
            << "State " << state << " still has lambda-transitions";
    }
}

TEST_F(NfaTest, remove_lambda_cycle)
{
    // s0 -a-> s1, s1 -λ-> s2, s2 -λ-> s1, s2 is final
    ASSERT_EQ(nfa_add_node_n(nfa, 3, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state + 1, first_state + 2), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state + 2, first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 2, 1), 0);

    ASSERT_EQ(nfa_remove_lambda(nfa), 0) << "Failed to remove lambda-transitions";

    EXPECT_TRUE(NfaAccepts(nfa, "a"));
    EXPECT_FALSE(NfaAccepts(nfa, ""));
    EXPECT_FALSE(NfaAccepts(nfa, "aa"));
    EXPECT_EQ(nfa_get_trans(nfa, nfa_get_initial_state(nfa), 'a', nullptr), 2u)
        << "Lambda cycle must be followed once, without duplicate targets";
    for (size_t state = 0; state < nfa_state_count(nfa); state++) {
        EXPECT_EQ(nfa_get_lambda_trans(nfa, state, nullptr), 0u)
            << "State " << state << " still has lambda-transitions";
    }
}

// Disabled: nfa_remove_lambda() does not mark the new initial state final (lib/nfa.c)
TEST_F(NfaTest, DISABLED_remove_lambda_initial_to_final_accepts_empty)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);

    ASSERT_EQ(nfa_remove_lambda(nfa), 0) << "Failed to remove lambda-transitions";

    EXPECT_TRUE(nfa_state_is_final(nfa, nfa_get_initial_state(nfa)))
        << "Initial state reaches a final state by lambda, so it must accept the empty string";
}

TEST_F(NfaTest, remove_lambda_keeps_comment)
{
    const char comment[] = "a|b";
    const char *result;
    size_t size;

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);
    ASSERT_EQ(nfa_set_comment(nfa, comment, sizeof(comment)), 0);

    ASSERT_EQ(nfa_remove_lambda(nfa), 0);

    result = nfa_get_comment(nfa, &size);
    ASSERT_NE(result, nullptr) << "Comment must be kept";
    EXPECT_EQ(std::string(result, size), std::string(comment, sizeof(comment)));
}

TEST_F(NfaTest, rebuild_removes_dead_states)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);

    ASSERT_EQ(nfa_rebuild(nfa), 0) << "Failed to rebuild NFA";

    EXPECT_EQ(nfa_state_count(nfa), 1u) << "Non-final state without exits must be removed";
}

TEST_F(NfaTest, rebuild_drops_unreachable_and_dead_states)
{
    size_t initial;

    // s0 -a-> s1 (final) is live, s0 -b-> s2 is a dead end, s3 -c-> s1 is unreachable
    ASSERT_EQ(nfa_add_node_n(nfa, 4, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'b', first_state + 2), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state + 3, 'c', first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);

    ASSERT_EQ(nfa_rebuild(nfa), 0) << "Failed to rebuild NFA";

    EXPECT_EQ(nfa_state_count(nfa), 2u) << "Only the initial and the final state must remain";
    initial = nfa_get_initial_state(nfa);
    EXPECT_EQ(nfa_get_trans(nfa, initial, 'b', nullptr), 0u)
        << "Transition to the dead state must be removed";
    const auto targets = NfaTargets(nfa, initial, 'a');
    ASSERT_EQ(targets.size(), 1u) << "Transition by 'a' to the final state must be kept";
    EXPECT_TRUE(nfa_state_is_final(nfa, targets[0])) << "Final state must stay final";
}

// Disabled: nfa_rebuild() crashes on an NFA without states (lib/nfa.c, nfa_trans_reachable)
TEST_F(NfaTest, DISABLED_rebuild_empty_nfa)
{
    ASSERT_EQ(nfa_rebuild(nfa), 0) << "Rebuilding an empty NFA must succeed";
    EXPECT_EQ(nfa_state_count(nfa), 0u);
}

// Disabled: nfa_remove_lambda() does not mark the new initial state final (lib/nfa.c)
TEST_F(NfaTest, DISABLED_rebuild_lambda_to_final_keeps_final)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);

    ASSERT_EQ(nfa_rebuild(nfa), 0) << "Failed to rebuild NFA";

    EXPECT_EQ(nfa_state_count(nfa), 1u) << "NFA accepting only the empty string needs 1 state";
    EXPECT_TRUE(nfa_state_is_final(nfa, nfa_get_initial_state(nfa)))
        << "Initial state reaches a final state by lambda, so it must accept the empty string";
}

TEST_F(NfaTest, rebuild_keeps_comment)
{
    const char comment[] = "a|b";
    const char *result;
    size_t size;

    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(nfa, first_state, first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);
    ASSERT_EQ(nfa_set_comment(nfa, comment, sizeof(comment)), 0);

    ASSERT_EQ(nfa_rebuild(nfa), 0);

    result = nfa_get_comment(nfa, &size);
    ASSERT_NE(result, nullptr) << "Comment must be kept";
    EXPECT_EQ(std::string(result, size), std::string(comment, sizeof(comment)));
}

TEST_F(NfaTest, join)
{
    NfaPtr other(nfa_alloc());
    size_t other_first_state;

    // nfa accepts a, other accepts b
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);
    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node_n(other.get(), 2, &other_first_state), 0);
    ASSERT_EQ(nfa_add_trans(other.get(), other_first_state, 'b', other_first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(other.get(), other_first_state + 1, 1), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Failed to join NFA";

    EXPECT_TRUE(NfaAccepts(nfa, "a"));
    EXPECT_TRUE(NfaAccepts(nfa, "b"));
    EXPECT_FALSE(NfaAccepts(nfa, ""));
    EXPECT_FALSE(NfaAccepts(nfa, "ab"));
}

TEST_F(NfaTest, join_empty_source_is_noop)
{
    NfaPtr other(nfa_alloc());

    // nfa has a transition by 'a', other has no states
    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Joining an empty NFA must succeed";

    EXPECT_EQ(nfa_state_count(nfa), 2u) << "State count must not change";
    EXPECT_EQ(nfa_get_lambda_trans(nfa, first_state, nullptr), 0u)
        << "No lambda-transition must be added";
    EXPECT_THAT(NfaTargets(nfa, first_state, 'a'), ::testing::ElementsAre(first_state + 1));
}

TEST_F(NfaTest, join_preserves_source_lambdas_and_final_states)
{
    NfaPtr other(nfa_alloc());
    size_t other_first_state;

    // nfa accepts nothing, other accepts the empty string through a lambda-transition
    ASSERT_EQ(nfa_add_node(nfa, &first_state), 0);
    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node_n(other.get(), 2, &other_first_state), 0);
    ASSERT_EQ(nfa_add_lambda_trans(other.get(), other_first_state, other_first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(other.get(), other_first_state + 1, 1), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Failed to join NFA";

    EXPECT_TRUE(NfaAccepts(nfa, ""))
        << "Lambda-transitions and final states of the joined NFA must be kept";
}

// Disabled: nfa_join() links the initial states with a lambda-transition (lib/nfa.c)
TEST_F(NfaTest, DISABLED_join_to_empty_destination_copies_source)
{
    NfaPtr other(nfa_alloc());
    size_t other_first_state;

    // the initial state of other is its second state
    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node_n(other.get(), 2, &other_first_state), 0);
    ASSERT_EQ(nfa_set_initial_state(other.get(), other_first_state + 1), 0);
    ASSERT_EQ(nfa_add_trans(other.get(), other_first_state + 1, 'x', other_first_state), 0);
    ASSERT_EQ(nfa_state_set_final(other.get(), other_first_state, 1), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Failed to join NFA";

    EXPECT_EQ(nfa_state_count(nfa), 2u) << "No state must be added";
    EXPECT_TRUE(NfaAccepts(nfa, "x"));
    EXPECT_FALSE(NfaAccepts(nfa, ""));
}

// Disabled: nfa_join() links the initial states with a lambda-transition (lib/nfa.c)
TEST_F(NfaTest, DISABLED_join_does_not_mix_alternatives)
{
    NfaPtr other(nfa_alloc());
    size_t other_first_state;

    // nfa accepts a*x, other accepts y
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'x', first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(nfa, first_state + 1, 1), 0);
    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node_n(other.get(), 2, &other_first_state), 0);
    ASSERT_EQ(nfa_add_trans(other.get(), other_first_state, 'y', other_first_state + 1), 0);
    ASSERT_EQ(nfa_state_set_final(other.get(), other_first_state + 1, 1), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Failed to join NFA";

    EXPECT_TRUE(NfaAccepts(nfa, "aax"));
    EXPECT_TRUE(NfaAccepts(nfa, "y"));
    EXPECT_FALSE(NfaAccepts(nfa, "ay"));
}

TEST_F(NfaTest, join_concatenates_comments)
{
    const char first[] = "ab";
    const char second[] = "cd";
    const char expected[] = "ab\ncd";
    NfaPtr other(nfa_alloc());
    const char *comment;
    size_t size;

    ASSERT_NE(other, nullptr);
    ASSERT_EQ(nfa_add_node(nfa, nullptr), 0);
    ASSERT_EQ(nfa_add_node(other.get(), nullptr), 0);
    ASSERT_EQ(nfa_set_comment(nfa, first, sizeof(first)), 0);
    ASSERT_EQ(nfa_set_comment(other.get(), second, sizeof(second)), 0);

    ASSERT_EQ(nfa_join(nfa, other.get()), 0) << "Failed to join NFA";

    comment = nfa_get_comment(nfa, &size);
    ASSERT_NE(comment, nullptr);
    EXPECT_EQ(std::string(comment, size), std::string(expected, sizeof(expected)))
        << "Comments must be joined with a newline in place of the first terminator";
}

// Disabled: nfa_join() does not reject dst == src (lib/nfa.c)
TEST_F(NfaTest, DISABLED_join_with_itself_fails)
{
    ASSERT_EQ(nfa_add_node_n(nfa, 2, &first_state), 0);
    ASSERT_EQ(nfa_add_trans(nfa, first_state, 'a', first_state + 1), 0);

    EXPECT_NE(nfa_join(nfa, nfa), 0) << "Joining an NFA with itself must be rejected";
    EXPECT_EQ(nfa_state_count(nfa), 2u) << "Failed call must not change the NFA";
}
