#ifndef NETWORK_MOCKS_H
#define NETWORK_MOCKS_H

#include "network/llm_client.h"

// Control functions for the mock driver
void mock_set_next_response_content(const char* content);
void mock_set_fail_next_n_calls(int n);
int mock_get_call_count(void);
const char* mock_get_last_request_model(void);
float mock_get_last_request_temperature(void);

// Reset mock state
void mock_reset(void);

#endif
