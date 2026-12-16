#include <gtest/gtest.h>

extern "C" {
#include <refa.h>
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

    // Creates 2 states and sets `index` (the first) and `index + 1`
    void AddTwoStates() { ASSERT_EQ(nfa_add_node_n(nfa, 2, &index), 0); }

    struct nfa *nfa = nullptr;
    size_t index = 0;
};

class NfaAddStatesTest : public NfaTest, public ::testing::WithParamInterface<size_t>
{
};

TEST(NfaLifecycleTest, allocation)
{
    struct nfa *nfa;

    nfa = nfa_alloc();

    ASSERT_NE(nfa, nullptr) << "Failed to allocate NFA";

    nfa_free(nfa);
}

TEST(NfaLifecycleTest, free_null) { nfa_free(nullptr); }

TEST_P(NfaAddStatesTest, add_states)
{
    const size_t count = GetParam();
    int result;

    for (size_t i = 0; i < count; i++) {
        result = nfa_add_node(nfa, nullptr);
        ASSERT_EQ(result, 0) << "Failed to add state " << i;
    }

    EXPECT_EQ(nfa_state_count(nfa), count)
        << "Added " << count << " states but result NFA has only " << nfa_state_count(nfa);
}

TEST_F(NfaTest, add_bulk_zero_states_fails)
{
    int result;

    result = nfa_add_node_n(nfa, 0, nullptr);
    ASSERT_NE(result, 0) << "Adding 0 states should fail";
    EXPECT_EQ(nfa_state_count(nfa), 0)
        << "Amount of states should not change " << nfa_state_count(nfa);
}

TEST_P(NfaAddStatesTest, add_bulk_states)
{
    const size_t count = GetParam();
    int result;

    result = nfa_add_node_n(nfa, count, nullptr);
    ASSERT_EQ(result, 0) << "Failed to add " << count << " states";
    EXPECT_EQ(nfa_state_count(nfa), count)
        << "Added " << count << " states but result NFA has only " << nfa_state_count(nfa);
}

INSTANTIATE_TEST_SUITE_P(StateCounts, NfaAddStatesTest, ::testing::Values(1, 2, 10, 1000),
                         [](const ::testing::TestParamInfo<size_t> &info) {
                             return "Count_" + std::to_string(info.param);
                         });

TEST_F(NfaTest, add_transition)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());

    result = nfa_add_trans(nfa, index, 'a', index + 1);
    ASSERT_EQ(result, 0) << "Failed to add transition between states";
    ASSERT_EQ(nfa_get_trans(nfa, index, 'a', &trans_list), 1)
        << "State " << index << " does not have transitions by 'a'";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have transition by 'a' to " << index + 1;
}

TEST_F(NfaTest, add_same_transition)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    result = nfa_add_trans(nfa, index, 'a', index + 1);
    ASSERT_EQ(result, 0) << "Failed to add transition between states";
    ASSERT_EQ(nfa_get_trans(nfa, index, 'a', &trans_list), 1)
        << "State " << index << " must have 1 transition by 'a'";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have transition by 'a' to " << index + 1;
}

TEST_F(NfaTest, remove_transition_fragile)
{
    int result;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    result = nfa_remove_trans(nfa, index, 'a', index + 1);
    ASSERT_EQ(result, 0) << "Failed to remove transition between states";
    EXPECT_EQ(nfa_get_trans(nfa, index, 'a', nullptr), 0)
        << "State " << index << " still have transitions by 'a'";
}

TEST_F(NfaTest, remove_nonexistent_transition)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    result = nfa_remove_trans(nfa, index, 'b', index + 1);
    ASSERT_NE(result, 0) << "Succed to remove nonexistent transition between states";
    ASSERT_EQ(nfa_get_trans(nfa, index, 'b', nullptr), 0)
        << "State " << index << " must not have transitions by 'b'";
    ASSERT_EQ(nfa_get_trans(nfa, index, 'a', &trans_list), 1)
        << "State " << index << " must have 1 transition by 'a'";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have transition by 'a' to " << index + 1;
}

TEST_F(NfaTest, remove_transition_nonexistent_state)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    result = nfa_remove_trans(nfa, index + 2, 'a', index);
    ASSERT_NE(result, 0) << "Succed to remove transition from nonexistent state";
    ASSERT_EQ(nfa_get_trans(nfa, index, 'a', &trans_list), 1)
        << "State " << index << " must have 1 transition by 'a'";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have transition by 'a' to " << index + 1;
}

TEST_F(NfaTest, add_lambda_transition)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());

    result = nfa_add_lambda_trans(nfa, index, index + 1);
    ASSERT_EQ(result, 0) << "Failed to add lambda-transition between states";
    ASSERT_EQ(nfa_get_lambda_trans(nfa, index, &trans_list), 1)
        << "State " << index << " does not have lambda-transitions";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have lambda-transition to " << index + 1;
}

TEST_F(NfaTest, add_same_lambda_transition_fragile)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_lambda_trans(nfa, index, index + 1);

    result = nfa_add_lambda_trans(nfa, index, index + 1);
    ASSERT_EQ(result, 0) << "Failed to add lambda-transition between states";
    ASSERT_EQ(nfa_get_lambda_trans(nfa, index, &trans_list), 1)
        << "State " << index << " must have 1 lambda-transitions";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index << " does not have lambda-transition to " << index + 1;
}

TEST_F(NfaTest, remove_all_transitions)
{
    int result;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);
    nfa_add_lambda_trans(nfa, index, index + 1);
    nfa_add_trans(nfa, index + 1, 'b', index);

    result = nfa_remove_trans_all(nfa, index);
    ASSERT_EQ(result, 0) << "Failed to remove all transitions from state " << index;
    EXPECT_EQ(nfa_get_trans(nfa, index, 'a', nullptr), 0)
        << "State " << index << " still has transitions by 'a'";
    EXPECT_EQ(nfa_get_lambda_trans(nfa, index, nullptr), 0)
        << "State " << index << " still has lambda-transitions";
    EXPECT_EQ(nfa_get_trans(nfa, index + 1, 'b', nullptr), 1)
        << "State " << index + 1 << " does not have transitions by 'b'";
}

TEST_F(NfaTest, copy_transitions)
{
    int result;
    size_t *trans_list;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);
    nfa_add_lambda_trans(nfa, index, index + 1);
    nfa_add_trans(nfa, index + 1, 'b', index);

    result = nfa_copy_trans(nfa, index + 1, index);
    ASSERT_EQ(result, 0) << "Failed to copy transitions from state " << index;
    ASSERT_EQ(nfa_get_trans(nfa, index + 1, 'a', &trans_list), 1)
        << "State " << index << " does not have 1 transition by 'a'";
    EXPECT_EQ(trans_list[0], index + 1)
        << "State " << index + 1 << " does not have transition by 'a' to " << index;
    EXPECT_EQ(nfa_get_lambda_trans(nfa, index + 1, nullptr), 0)
        << "State " << index + 1 << " must not have lambda-transitions";
    ASSERT_EQ(nfa_get_trans(nfa, index + 1, 'b', &trans_list), 1)
        << "State " << index + 1 << " does not have 1 transition by 'b'";
    EXPECT_EQ(trans_list[0], index)
        << "State " << index + 1 << " does not have transition by 'b' to " << index;
}

TEST_F(NfaTest, set_final)
{
    int result;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    result = nfa_state_set_final(nfa, index + 1, 1);
    ASSERT_EQ(result, 0) << "Failed to mark state " << index + 1 << " as final";
    EXPECT_FALSE(nfa_state_is_final(nfa, index))
        << "State " << index << " must not be a final state";
    EXPECT_TRUE(nfa_state_is_final(nfa, index + 1))
        << "State " << index + 1 << "must be a final state";
}

TEST_F(NfaTest, reset_final)
{
    int result;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);
    nfa_state_set_final(nfa, index + 1, 1);

    result = nfa_state_set_final(nfa, index + 1, 0);
    ASSERT_EQ(result, 0) << "Failed to mark state " << index + 1 << " as final";
    EXPECT_FALSE(nfa_state_is_final(nfa, index))
        << "State " << index << " must not be a final state";
    EXPECT_FALSE(nfa_state_is_final(nfa, index + 1))
        << "State " << index + 1 << "must be a final state";
}

TEST_F(NfaTest, check_final)
{
    bool final1, final2;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);
    nfa_state_set_final(nfa, index + 1, 1);

    final1 = nfa_state_is_final(nfa, index);
    final2 = nfa_state_is_final(nfa, index + 1);

    EXPECT_FALSE(final1) << "Check for final state returned " << final1 << " instead of false";
    EXPECT_TRUE(final2) << "Check for final state returned " << final2 << " instead of true";
}

TEST_F(NfaTest, rebuild1)
{
    int result;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_lambda_trans(nfa, index, index + 1);

    result = nfa_rebuild(nfa);
    ASSERT_EQ(result, 0) << "Failed to rebuild NFA";
    EXPECT_EQ(nfa_state_count(nfa), 1)
        << "After rebuild NFA must have only 1 state instead of " << nfa_state_count(nfa);
}
/*
TEST_F(NfaTest, rebuild2) {
            int result;

            ASSERT_NO_FATAL_FAILURE(AddTwoStates());
        nfa_add_lambda_trans(nfa, index, index + 1);
        nfa_state_set_final(nfa, index + 1, 1);

        result = nfa_rebuild(nfa);

        ASSERT_EQ(result, 0) <<
        "Failed to rebuild NFA";
        ASSERT_EQ(nfa_state_count(nfa), 1) <<
        "After rebuild NFA must have only 1 state instead of " << nfa_state_count(nfa);
        ASSERT_TRUE(nfa_state_is_final(nfa, index)) <<
        "After rebuild state " << index << " must become a final state";

    }*/

TEST_F(NfaTest, join_fragile)
{
    struct nfa *other;
    int result;
    size_t other_index;

    ASSERT_NO_FATAL_FAILURE(AddTwoStates());
    nfa_add_trans(nfa, index, 'a', index + 1);

    other = nfa_alloc();
    ASSERT_NE(other, nullptr);
    nfa_add_node_n(other, 2, &other_index);
    nfa_add_trans(other, other_index, 'b', other_index + 1);
    nfa_state_set_final(other, other_index + 1, 1);

    result = nfa_join(nfa, other);
    ASSERT_EQ(result, 0) << "Failed to join NFA";

    nfa_remove_lambda(nfa);

    index = nfa_get_initial_state(nfa);
    EXPECT_EQ(nfa_get_trans(nfa, index, 'a', nullptr), 1)
        << "State " << index << " does not have transitions by 'a'";
    EXPECT_EQ(nfa_get_trans(nfa, index, 'b', nullptr), 1)
        << "State " << index << " does not have transitions by 'b'";

    nfa_free(other);
}
