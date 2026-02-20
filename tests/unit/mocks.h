#ifndef UNIT_MOCKS_H
#define UNIT_MOCKS_H

// Set the mock response for the next LLM call.
// The string is duplicated, so the caller can free their copy.
void set_mock_llm_response(const char* response);

#endif // UNIT_MOCKS_H
