#ifndef CORE_SKILLS_H
#define CORE_SKILLS_H

// Parses skills directory and returns a JSON string representing the skill list.
// The JSON format is: [{"skill_name": "...", "skill_desc": "..."}, ...]
// base_path: The directory containing skill subdirectories (e.g., "skills/")
// Returns: Allocated JSON string (caller must free), or NULL on failure.
char* skills_get_json_list(const char* base_path);

// Loads the content of a specific skill.
// skill_name: The name of the skill directory (e.g., "user-hobby")
// base_path: The base skills directory
// Returns: Allocated JSON string {"skill_name": "...", "skill_content": "..."}
char* skills_load_content(const char* base_path, const char* skill_name);

#endif // CORE_SKILLS_H
