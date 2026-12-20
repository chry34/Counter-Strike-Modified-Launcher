#ifndef CSLDR_STUDIO_CACHE_H
#define CSLDR_STUDIO_CACHE_H

struct cl_entity_s;
struct model_s;
struct studiohdr_s;

typedef struct
{
	bool mirror_shell;
	bool mirror_model;
	float origin[3];
	float fov_override;
} studio_config_t;

typedef struct studio_cache_s
{
	char name[64]; // name of the model file
	struct studio_cache_s *children[4];

	// header fields
	int header_length;

	// configuration
	studio_config_t config;
} studio_cache_t;

studio_cache_t *CSLDR_GetStudioCache(struct model_s *model, struct studiohdr_s *header);
studio_cache_t *CSLDR_EntityStudioCache(struct cl_entity_s *entity);
bool CSLDR_ShouldMirrorViewmodel(struct cl_entity_s *vm);
bool CSLDR_ShouldMirrorShell(void);
void CSLDR_UpdateStudioCaches(void);
void CSLDR_StudioConfigFlush_f(void);

#endif // CSLDR_STUDIO_CACHE_H
