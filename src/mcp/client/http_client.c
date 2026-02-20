#include "mcp/client/http_client.h"
#include "utils/logger.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

struct MemoryStruct {
    char *memory;
    size_t size;
};

static size_t WriteMemoryCallback(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct MemoryStruct *mem = (struct MemoryStruct *)userp;
    
    char *ptr = realloc(mem->memory, mem->size + realsize + 1);
    if (!ptr) {
        // Out of memory
        return 0;
    }
    
    mem->memory = ptr;
    memcpy(&(mem->memory[mem->size]), contents, realsize);
    mem->size += realsize;
    mem->memory[mem->size] = 0;
    
    return realsize;
}

// Case-insensitive string comparison for headers
static int strcasecmp_custom(const char *s1, const char *s2) {
    while (*s1 && *s2) {
        if (tolower((unsigned char)*s1) != tolower((unsigned char)*s2))
            return -1;
        s1++;
        s2++;
    }
    return tolower((unsigned char)*s1) - tolower((unsigned char)*s2);
}

// Header callback to capture Mcp-Session-Id
static size_t HeaderCallback(char *buffer, size_t size, size_t nitems, void *userdata) {
    McpHttpClient *client = (McpHttpClient *)userdata;
    size_t numbytes = size * nitems;
    
    // We need a null-terminated string to parse
    char *line = malloc(numbytes + 1);
    if (!line) return numbytes;
    memcpy(line, buffer, numbytes);
    line[numbytes] = 0;
    
    // Trim trailing CRLF
    size_t len = strlen(line);
    while (len > 0 && (line[len-1] == '\r' || line[len-1] == '\n')) {
        line[len-1] = 0;
        len--;
    }
    
    // Check for Mcp-Session-Id
    // Format: "Header-Name: Value"
    char *colon = strchr(line, ':');
    if (colon) {
        *colon = 0;
        char *key = line;
        char *val = colon + 1;
        while (*val == ' ') val++; // Skip spaces
        
        // Use a case-insensitive check for the header name
        if (strcasecmp_custom(key, "Mcp-Session-Id") == 0 || 
            strcasecmp_custom(key, "X-Mcp-Session-Id") == 0) { // Support both just in case
            
            if (client->session_id) free(client->session_id);
            client->session_id = strdup(val);
            LOG_I("[MCP] Captured Session ID: %s", client->session_id);
        }
    }
    
    free(line);
    return numbytes;
}

// Helper to parse SSE data from a full response buffer
// Returns a newly allocated string containing the concatenated data (caller must free)
static char* parse_sse_response(const char *sse_payload) {
    sds full_data = sdsempty();
    char *payload_copy = strdup(sse_payload);
    char *saveptr;
    char *line = strtok_r(payload_copy, "\n", &saveptr);
    
    while (line) {
        // Handle CR if present
        size_t len = strlen(line);
        if (len > 0 && line[len-1] == '\r') {
            line[len-1] = '\0';
        }
        
        if (strncmp(line, "data:", 5) == 0) {
            char *d = line + 5;
            while (*d == ' ') d++; // Skip spaces
            
            // If previous data exists, add newline?
            // SSE spec: "If the data buffer is not empty, append a U+000A LINE FEED character"
            if (sdslen(full_data) > 0) {
                full_data = sdscat(full_data, "\n");
            }
            full_data = sdscat(full_data, d);
        }
        
        line = strtok_r(NULL, "\n", &saveptr);
    }
    
    free(payload_copy);
    
    if (sdslen(full_data) == 0) {
        sdsfree(full_data);
        return NULL;
    }
    
    char *ret = strdup(full_data);
    sdsfree(full_data);
    return ret;
}

McpHttpClient *mcp_http_client_create(const char *url, const char *api_key) {
    McpHttpClient *c = (McpHttpClient *)malloc(sizeof(McpHttpClient));
    if (!c) return NULL;
    
    c->base_url = strdup(url);
    c->api_key = api_key ? strdup(api_key) : NULL;
    c->session_id = NULL;
    c->response_buffer = sdsempty();
    
    return c;
}

void mcp_http_client_destroy(McpHttpClient *client) {
    if (!client) return;
    if (client->base_url) free(client->base_url);
    if (client->api_key) free(client->api_key);
    if (client->session_id) free(client->session_id);
    sdsfree(client->response_buffer);
    free(client);
}

void mcp_http_client_reset_session(McpHttpClient *client) {
    if (!client) return;
    if (client->session_id) {
        free(client->session_id);
        client->session_id = NULL;
    }
}

char *mcp_http_client_send_message(McpHttpClient *client, const char *json_payload) {
    if (!client || !client->base_url) return NULL;
    
    CURL *curl;
    CURLcode res;
    struct MemoryStruct chunk;
    
    chunk.memory = malloc(1);
    chunk.size = 0;
    if (!chunk.memory) return NULL;
    chunk.memory[0] = '\0';
    
    curl = curl_easy_init();
    if (!curl) {
        free(chunk.memory);
        return NULL;
    }
    
    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json, text/event-stream");
    
    if (client->api_key) {
         char auth[512];
         snprintf(auth, sizeof(auth), "Authorization: Bearer %s", client->api_key);
         headers = curl_slist_append(headers, auth);
    }
    
    if (client->session_id) {
        char session_header[512];
        snprintf(session_header, sizeof(session_header), "Mcp-Session-Id: %s", client->session_id);
        headers = curl_slist_append(headers, session_header);
    }
    
    curl_easy_setopt(curl, CURLOPT_URL, client->base_url);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_payload);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemoryCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, client);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L); // 60s timeout for tools
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    
    res = curl_easy_perform(curl);
    
    char *final_response = NULL;
    
    if (res != CURLE_OK) {
        LOG_E("[MCP] POST failed: %s", curl_easy_strerror(res));
    } else {
        long response_code;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
        
        char *ct = NULL;
        curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &ct);
        
        if (response_code >= 200 && response_code < 300) {
            if (ct && strstr(ct, "text/event-stream")) {
                // Parse SSE
                LOG_D("[MCP] Received SSE stream response");
                final_response = parse_sse_response(chunk.memory);
            } else {
                // Assume JSON or plain text
                LOG_D("[MCP] Received JSON response");
                final_response = strdup(chunk.memory);
            }
        } else {
            LOG_E("[MCP] HTTP Error %ld: %s", response_code, chunk.memory);
        }
    }
    
    free(chunk.memory);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    
    return final_response;
}
