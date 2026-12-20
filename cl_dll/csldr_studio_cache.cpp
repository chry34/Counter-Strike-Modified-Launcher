#include "hud.h"
#include "cl_util.h"
#include "com_model.h"
#include "studio.h"
#include "r_studioint.h"
#include "cl_entity.h"

#include "csldr_keyvalue.h"
#include "csldr_studio_cache.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern engine_studio_api_t IEngineStudio;

#define MAX_CACHED 4096

// 32-bit FNV-1a hash
#define FNV_OFFSET_BASIS32 0x811c9dc5u
#define FNV_PRIME32 0x01000193u

static inline uint32_t HashString(const char *s)
{
	uint32_t hash = FNV_OFFSET_BASIS32;

	for (; *s; s++)
	{
		hash ^= (unsigned char)*s;
		hash *= FNV_PRIME32;
	}

	return hash;
}

static int cache_count;
static studio_cache_t cache_array[MAX_CACHED];
static studio_cache_t *cache_head;

static bool ParseBoolean(keyValue_t *key, const char *path)
{
	if (key->type != keyValueString)
	{
		gEngfuncs.Con_Printf("Expected boolean value for option %s in %s\n", key->name, path);
		return false;
	}

	return atoi(key->string) ? true : false;
}

static float ParseFloat(keyValue_t *key, const char *path)
{
	if (key->type != keyValueString)
	{
		gEngfuncs.Con_Printf("Expected float value for option %s in %s\n", key->name, path);
		return 0.0f;
	}

	return (float)atof(key->string);
}

static void ParseVector(keyValue_t *key, const char *path, float *dest)
{
	float temp[3];

	if (key->type != keyValueString)
	{
		gEngfuncs.Con_Printf("Expected vector value for option %s in %s\n", key->name, path);
		return;
	}

	if (sscanf(key->string, "%f %f %f", &temp[0], &temp[1], &temp[2]) != 3)
	{
		gEngfuncs.Con_Printf("Bad vector value '%s' for option %s in %s\n", key->string, key->name, path);
	}
	else
	{
		dest[0] = temp[0];
		dest[1] = temp[1];
		dest[2] = temp[2];
	}
}

static void ClearConfig(studio_cache_t *cache)
{
	memset(&cache->config, 0, sizeof(cache->config));
}

static void CopyWithoutExtension(char *dst, size_t dst_size, const char *src)
{
	size_t i = 0;
	while (src[i] && src[i] != '.' && i + 1 < dst_size)
	{
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
}

static void ParseConfig(studio_cache_t *cache)
{
	ClearConfig(cache);

	char modelname[64];
	char config_path[128];
	CopyWithoutExtension(modelname, sizeof(modelname), cache->name);
	snprintf(config_path, sizeof(config_path), "%s.txt", modelname);

	char *text = (char *)gEngfuncs.COM_LoadFile(config_path, 5, NULL);
	if (!text)
		return;

	keyValue_t root;
	if (!KeyValueParse(&root, text))
	{
		gEngfuncs.Con_Printf("Could not parse file %s\n", config_path);
		KeyValueFree(&root);
		gEngfuncs.COM_FreeFile(text);
		return;
	}

	for (int i = 0; i < root.numSubkeys; i++)
	{
		keyValue_t *subkey = &root.subkeys[i];

		if (!strcmp(subkey->name, "mirror_shell"))
		{
			cache->config.mirror_shell = ParseBoolean(subkey, config_path);
		}
		else if (!strcmp(subkey->name, "mirror_model"))
		{
			cache->config.mirror_model = ParseBoolean(subkey, config_path);
		}
		else if (!strcmp(subkey->name, "origin"))
		{
			ParseVector(subkey, config_path, cache->config.origin);
		}
		else if (!strcmp(subkey->name, "fov_override"))
		{
			cache->config.fov_override = ParseFloat(subkey, config_path);
			if (cache->config.fov_override < 1.0f || cache->config.fov_override > 179.0f)
			{
				gEngfuncs.Con_Printf("Value out of range for option %s in %s (min 1, max 179)\n", subkey->name, config_path);
				cache->config.fov_override = 0.0f;
			}
		}
		else
		{
			gEngfuncs.Con_Printf("Unrecognized option %s in %s\n", subkey->name, config_path);
		}
	}

	KeyValueFree(&root);
	gEngfuncs.COM_FreeFile(text);
}

static void BuildStudioCache(studio_cache_t *cache, model_t *model, studiohdr_t *header)
{
	strncpy(cache->name, model->name, sizeof(cache->name) - 1);
	cache->name[sizeof(cache->name) - 1] = '\0';
	cache->header_length = header->length;
	ParseConfig(cache);
}

studio_cache_t *CSLDR_GetStudioCache(model_t *model, studiohdr_t *header)
{
	if (!model || !header || !model->name[0])
		return NULL;

	uint32_t name_hash = HashString(model->name);

	studio_cache_t **p = &cache_head;
	for (uint32_t h = name_hash; *p; h <<= 2)
	{
		if (!strcmp(model->name, (*p)->name))
		{
			if (header->length != (*p)->header_length)
			{
				(*p)->header_length = header->length;
				ParseConfig(*p);
			}
			return *p;
		}

		p = &(*p)->children[h >> 30];
	}

	if (cache_count >= MAX_CACHED)
	{
		gEngfuncs.Con_Printf("Studio model cache full\n");
		return NULL;
	}

	*p = &cache_array[cache_count++];
	memset(*p, 0, sizeof(**p));
	BuildStudioCache(*p, model, header);
	return *p;
}

studio_cache_t *CSLDR_EntityStudioCache(cl_entity_t *entity)
{
	if (!entity)
		return NULL;

	model_t *model = entity->model;
	if (!model || model->type != mod_studio)
		return NULL;

	studiohdr_t *studiohdr = (studiohdr_t *)model->cache.data;
	if (!studiohdr)
		return NULL;

	return CSLDR_GetStudioCache(model, studiohdr);
}

bool CSLDR_ShouldMirrorViewmodel(cl_entity_t *vm)
{
	studio_cache_t *cache = CSLDR_EntityStudioCache(vm);
	if (!cache)
		return false;

	return cache->config.mirror_model;
}

bool CSLDR_ShouldMirrorShell(void)
{
	studio_cache_t *cache = CSLDR_EntityStudioCache(gEngfuncs.GetViewModel());
	if (!cache)
		return false;

	return cache->config.mirror_shell ^ cache->config.mirror_model;
}

void CSLDR_UpdateStudioCaches(void)
{
	static model_t *last_world = NULL;

	model_t *world = gEngfuncs.pfnGetModelByIndex(1);
	if (world == last_world)
		return;

	last_world = world;
	if (!world)
		return;

	for (int i = 1; ; i++)
	{
		model_t *model = IEngineStudio.GetModelByIndex(i);
		if (!model)
			break;

		if (model->type != mod_studio)
			continue;

		studiohdr_t *header = (studiohdr_t *)IEngineStudio.Mod_Extradata(model);
		if (header)
			(void)CSLDR_GetStudioCache(model, header);
	}
}

void CSLDR_StudioConfigFlush_f(void)
{
	for (int i = 0; i < cache_count; i++)
	{
		ParseConfig(&cache_array[i]);
	}
}
