#include "embedding.h"
#include "llama.h"

#include <string>
#include <vector>
#include <iostream>
#include <cmath>
#include <cstring>

static llama_model* g_model = nullptr;
static llama_context* g_ctx = nullptr;
static int g_n_embd = 0;

static void custom_log_callback(enum ggml_log_level level, const char * text, void * user_data) {
    // Only print errors
    if (level >= GGML_LOG_LEVEL_ERROR) {
        fprintf(stderr, "%s", text);
    }
}

extern "C" int embedding_init(const char* model_path) {
    if (g_model) return 0; // Already initialized

    llama_log_set(custom_log_callback, NULL);
    llama_backend_init();

    llama_model_params model_params = llama_model_default_params();
    // model_params.n_gpu_layers = 99; // Uncomment if GPU support is available and desired

    g_model = llama_model_load_from_file(model_path, model_params);
    if (!g_model) {
        fprintf(stderr, "Failed to load model from %s\n", model_path);
        return -1;
    }

    g_n_embd = llama_model_n_embd(g_model);

    llama_context_params ctx_params = llama_context_default_params();
    ctx_params.embeddings = true; // Enable embeddings
    ctx_params.n_ctx = 2048; // Sufficient context for embeddings
    ctx_params.pooling_type = LLAMA_POOLING_TYPE_CLS; // Use CLS pooling for BERT/BGE models

    g_ctx = llama_init_from_model(g_model, ctx_params);
    if (!g_ctx) {
        fprintf(stderr, "Failed to create context\n");
        llama_model_free(g_model);
        g_model = nullptr;
        return -1;
    }

    return 0;
}

extern "C" void embedding_cleanup() {
    if (g_ctx) {
        llama_free(g_ctx);
        g_ctx = nullptr;
    }
    if (g_model) {
        llama_model_free(g_model);
        g_model = nullptr;
    }
    llama_backend_free();
}

extern "C" int embedding_get_dim() {
    return g_n_embd;
}

extern "C" int embedding_get(const char* text, float* embedding, int dim) {
    if (!g_ctx || !g_model) return -1;
    if (dim != g_n_embd) {
        fprintf(stderr, "Dimension mismatch: expected %d, got %d\n", g_n_embd, dim);
        return -1;
    }

    // Tokenize
    std::string prompt = " " + std::string(text); // Add space prefix
    const struct llama_vocab * vocab = llama_model_get_vocab(g_model);
    
    // First pass: get length
    int n_tokens = llama_tokenize(vocab, prompt.c_str(), prompt.length(), NULL, 0, true, false);
    if (n_tokens < 0) {
        n_tokens = -n_tokens;
    }
    
    std::vector<llama_token> tokens(n_tokens);
    // Second pass: tokenize
    int check = llama_tokenize(vocab, prompt.c_str(), prompt.length(), tokens.data(), n_tokens, true, false);
    
    // Create batch
    llama_batch batch = llama_batch_init(n_tokens, 0, 1);
    for (int i = 0; i < n_tokens; i++) {
        batch.token[i] = tokens[i];
        batch.pos[i] = i;
        batch.n_seq_id[i] = 1;
        batch.seq_id[i][0] = 0;
        batch.logits[i] = true; // Request embeddings
    }
    batch.n_tokens = n_tokens;

    // Use llama_encode instead of llama_decode for embeddings.
    if (llama_encode(g_ctx, batch) != 0) {
        fprintf(stderr, "Encode failed\n");
        llama_batch_free(batch);
        return -1;
    }

    // Get embedding from the sequence 0 (pooled)
    float* emb = llama_get_embeddings_seq(g_ctx, 0);
    
    if (emb) {
        // Normalize
        float norm = 0;
        for (int i = 0; i < g_n_embd; i++) norm += emb[i] * emb[i];
        norm = sqrt(norm);
        if (norm > 0) {
            for (int i = 0; i < g_n_embd; i++) embedding[i] = emb[i] / norm;
        } else {
            for (int i = 0; i < g_n_embd; i++) embedding[i] = 0.0f;
        }
    } else {
        fprintf(stderr, "Failed to get embeddings\n");
        llama_batch_free(batch);
        return -1;
    }
    
    llama_batch_free(batch);
    return 0;
}
