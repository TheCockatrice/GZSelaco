/*
** vk_pipelinelist.cpp
**
** Remembers which graphics pipelines the game has used and creates them
** again while a level loads, instead of on the frame that first needs them.
**
** Every pipeline is one line of text:
**   <render pass key> <pipeline key> <vertex format> <user shader>
** The vertex format and the user shader are described by content, because
** their indices depend on the order in which things were loaded.
**
** The initial list comes from vkpipelines.txt in the game data. Pipelines
** that are missing from it are added to pipelinelist.txt in the cache
** directory as they are encountered.
*/

#include <algorithm>
#include <sstream>
#include <thread>
#include <atomic>

#include "vk_renderpass.h"
#include "vulkan/system/vk_renderdevice.h"
#include "vulkan/textures/vk_renderbuffers.h"
#include "vulkan/shaders/vk_shader.h"
#include "zvulkan/vulkanbuilders.h"
#include "filesystem.h"
#include "textures.h"
#include "m_crc32.h"
#include "c_cvars.h"
#include "i_time.h"
#include "printf.h"

static const char *const PipelineListHeader = "pipelinelist 1";
static const char *const NoUserShader = "-";

CVAR(Bool, vk_precache_pipelines, true, CVAR_ARCHIVE | CVAR_GLOBALCONFIG)

static std::string DescribeUserShader(int effectState)
{
	unsigned index = effectState - FIRST_USER_SHADER;
	if (effectState < FIRST_USER_SHADER || index >= usershaders.Size())
		return NoUserShader;

	const auto &desc = usershaders[index];
	std::ostringstream out;
	out << (int)desc.shaderType << ':' << crc32(0, (const Bytef*)desc.defines.GetChars(), (unsigned)desc.defines.Len()) << ':' << desc.shader.GetChars();
	return out.str();
}

std::string VkRenderPassManager::DescribePipeline(const VkRenderPassKey &pass, const VkPipelineKey &key)
{
	const VkVertexFormat &fmt = VertexFormats[key.VertexFormat];

	std::ostringstream out;
	out << pass.DepthStencil << ' ' << pass.Samples << ' ' << pass.DrawBuffers << ' ' << (int)pass.DrawBufferFormat << ' '
		<< key.RenderStyle.AsDWORD << ' ' << key.SpecialEffect << ' ' << (key.EffectState < FIRST_USER_SHADER ? key.EffectState : FIRST_USER_SHADER) << ' '
		<< key.AlphaTest << ' ' << key.DepthWrite << ' ' << key.DepthTest << ' ' << key.DepthFunc << ' ' << key.DepthClamp << ' ' << key.DepthBias << ' '
		<< key.StencilTest << ' ' << key.StencilPassOp << ' ' << key.ColorMask << ' ' << key.CullMode << ' ' << key.DrawType << ' ' << key.NumTextureLayers << ' '
		<< fmt.NumBindingPoints << ' ' << fmt.Stride << ' ' << fmt.Attrs.size();
	for (const auto &attr : fmt.Attrs)
		out << ' ' << attr.binding << ' ' << attr.location << ' ' << attr.format << ' ' << attr.offset;
	out << ' ' << DescribeUserShader(key.EffectState);
	return out.str();
}

// Returns false if the line is damaged or refers to something that does not exist in this game.
bool VkRenderPassManager::ParsePipeline(const std::string &line, VkRenderPassKey &pass, VkPipelineKey &key)
{
	std::istringstream in(line);
	int format = 0, numBindings = 0, numAttrs = 0;
	size_t stride = 0;

	pass = {};
	memset((void*)&key, 0, sizeof(key));
	in >> pass.DepthStencil >> pass.Samples >> pass.DrawBuffers >> format
		>> key.RenderStyle.AsDWORD >> key.SpecialEffect >> key.EffectState
		>> key.AlphaTest >> key.DepthWrite >> key.DepthTest >> key.DepthFunc >> key.DepthClamp >> key.DepthBias
		>> key.StencilTest >> key.StencilPassOp >> key.ColorMask >> key.CullMode >> key.DrawType >> key.NumTextureLayers
		>> numBindings >> stride >> numAttrs;
	pass.DrawBufferFormat = (VkFormat)format;

	if (!in || pass.DrawBuffers < 1 || pass.DrawBuffers > 3 || key.DepthFunc < 0 || key.DepthFunc > 2 ||
		key.StencilPassOp < 0 || key.StencilPassOp > 2 || key.DrawType < 0 || key.DrawType > 4 ||
		key.NumTextureLayers < 0 || key.NumTextureLayers > 64 || numBindings < 1 || numBindings > VATTR_MAX || numAttrs < 0 || numAttrs > VATTR_MAX)
		return false;

	FVertexBufferAttribute attrs[VATTR_MAX] = {};
	for (int i = 0; i < numAttrs; i++)
	{
		in >> attrs[i].binding >> attrs[i].location >> attrs[i].format >> attrs[i].offset;
		if (!in || attrs[i].binding < 0 || attrs[i].binding >= numBindings || attrs[i].location < 0 || attrs[i].location >= VATTR_MAX ||
			attrs[i].format < 0 || attrs[i].format > VFmt_Byte4_UInt)
			return false;
	}

	std::string shader;
	in >> std::ws;
	std::getline(in, shader);
	if (shader.empty())
		return false;

	if (shader != NoUserShader)
	{
		key.EffectState = -1;
		for (unsigned i = 0; i < usershaders.Size(); i++)
		{
			if (DescribeUserShader(i + FIRST_USER_SHADER) == shader)
			{
				key.EffectState = i + FIRST_USER_SHADER;
				break;
			}
		}
	}

	auto type = pass.DrawBuffers > 1 ? GBUFFER_PASS : NORMAL_PASS;
	auto shaders = fb->GetShaderManager();
	VkShaderProgram *program = nullptr;
	if (key.SpecialEffect != EFF_NONE)
		program = shaders->GetEffect(key.SpecialEffect, type);
	else if (key.EffectState >= 0)
		program = shaders->Get(key.EffectState, key.AlphaTest, type);
	if (!program || !program->vert || !program->frag)
		return false;

	key.VertexFormat = GetVertexFormat(numBindings, numAttrs, stride, attrs);
	return true;
}

static void AddLines(const char *data, size_t size, std::set<std::string> &lines)
{
	std::istringstream in(std::string(data, size));
	std::string line;
	auto readLine = [&]()
	{
		if (!std::getline(in, line))
			return false;
		// Git may check out text files with Windows line endings.
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		return true;
	};

	if (!readLine() || line != PipelineListHeader)
		return;
	while (readLine())
	{
		if (!line.empty())
			lines.insert(line);
	}
}

void VkRenderPassManager::LoadPipelineList()
{
	int lump = fileSystem.CheckNumForFullName("vkpipelines.txt");
	if (lump >= 0)
	{
		auto data = fileSystem.ReadFile(lump);
		AddLines(data.string(), data.size(), KnownPipelines);
	}

	FileReader fr;
	if (fr.OpenFile(ListFilename.GetChars()))
	{
		auto data = fr.Read();
		AddLines(data.string(), data.size(), LocalPipelines);
		KnownPipelines.insert(LocalPipelines.begin(), LocalPipelines.end());
	}
	PipelineListLoaded = true;
}

// Called for every pipeline that had to be created while rendering.
void VkRenderPassManager::RememberPipeline(const VkRenderPassKey &pass, const VkPipelineKey &key)
{
	CacheDirty = true;
	if (!PipelineListLoaded)
		LoadPipelineList();

	std::string line = DescribePipeline(pass, key);
	if (!KnownPipelines.insert(line).second)
		return;

	// Written immediately so that nothing is lost if the game does not exit cleanly.
	LocalPipelines.insert(line);
	std::string text = PipelineListHeader;
	text += '\n';
	for (const auto &entry : LocalPipelines)
		text += entry + '\n';

	std::unique_ptr<FileWriter> fw(FileWriter::Open(ListFilename.GetChars()));
	if (fw)
		fw->Write(text.data(), text.size());
}

// Creates all remembered pipelines that do not exist yet. Must not be called before the render buffers
// exist, because the render passes depend on their formats.
void VkRenderPassManager::PrecachePipelines()
{
	if (!vk_precache_pipelines || fb->GetBuffers()->GetWidth() == 0)
		return;
	if (!PipelineListLoaded)
		LoadPipelineList();

	struct Job
	{
		VkRenderPassSetup *Setup;
		VkPipelineKey Key;
		std::unique_ptr<VulkanPipeline> Result;
	};
	std::vector<Job> jobs;
	const int samples = fb->GetBuffers()->GetSceneSamples();

	// Everything that changes the manager's own state happens here, so that the threads only read it.
	for (const auto &line : KnownPipelines)
	{
		VkRenderPassKey pass;
		VkPipelineKey key;
		if (!ParsePipeline(line, pass, key) || (pass.Samples != 1 && pass.Samples != samples))
			continue;
		auto setup = GetRenderPass(pass);
		if (setup->Pipelines.find(key) != setup->Pipelines.end())
			continue;
		setup->GetRenderPass(0);
		GetPipelineLayout(key.NumTextureLayers);
		jobs.push_back({ setup, key, nullptr });
	}

	if (!jobs.empty())
	{
		uint64_t start = I_msTime();
		std::atomic<size_t> next{ 0 };
		auto work = [&]()
		{
			for (size_t i = next++; i < jobs.size(); i = next++)
			{
				try
				{
					jobs[i].Result = jobs[i].Setup->CreatePipeline(jobs[i].Key);
				}
				catch (...)
				{
					// Not fatal here. If the pipeline is really needed, rendering reports the error.
				}
			}
		};

		// Leave some cores to the texture and sound threads.
		size_t numThreads = std::min<size_t>(std::max(std::thread::hardware_concurrency() / 2, 1u), jobs.size());
		std::vector<std::thread> threads;
		for (size_t i = 1; i < numThreads; i++)
			threads.emplace_back(work);
		work();
		for (auto &thread : threads)
			thread.join();

		for (auto &job : jobs)
		{
			if (job.Result)
				job.Setup->Pipelines[job.Key] = std::move(job.Result);
		}
		CacheDirty = true;
		DPrintf(DMSG_NOTIFY, "Created %d pipelines in %d ms\n", (int)jobs.size(), (int)(I_msTime() - start));
	}

	if (CacheDirty)
		SavePipelineCache();
}
