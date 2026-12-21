// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "git.h"

#include <git2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct tic_git
{
    git_repository* repo;
};

static const char Branch[] = "refs/heads/main";
static const char Tracking[] = "refs/remotes/origin/main";

static void clear(tic_git_result* result)
{
    memset(result, 0, sizeof *result);
}

// libgit2's last error, after what failed.
static bool fail(tic_git_result* result, const char* what)
{
    const git_error* error = git_error_last();
    snprintf(result->error, sizeof result->error, "%s: %s", what, error && error->message ? error->message : "unknown error");
    return false;
}

static bool allowed(const char* url, bool local, tic_git_result* result)
{
    if(strncmp(url, "https://", 8) == 0 || local)
        return true;

    snprintf(result->error, sizeof result->error, "only https:// addresses: %s", url);
    return false;
}

static void start(void)
{
    static bool started;

    if(!started)
    {
        git_libgit2_init();
        started = true;
    }
}

static tic_git* wrap(git_repository* repo)
{
    tic_git* git = calloc(1, sizeof *git);

    if(git)
        git->repo = repo;
    else
        git_repository_free(repo);

    return git;
}

tic_git* tic_git_open(const char* path, tic_git_result* result)
{
    clear(result);
    start();

    git_repository* repo = NULL;

    if(git_repository_open_bare(&repo, path) != 0)
    {
        git_repository_init_options options;
        git_repository_init_options_init(&options, GIT_REPOSITORY_INIT_OPTIONS_VERSION);
        options.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_MKPATH;
        options.initial_head = "main";

        if(git_repository_init_ext(&repo, path, &options) != 0)
        {
            fail(result, "can't make the repository");
            return NULL;
        }
    }

    return wrap(repo);
}

void tic_git_close(tic_git* git)
{
    if(git)
    {
        git_repository_free(git->repo);
        free(git);
    }
}

// The token as the password of https; any user name will do for GitHub
// and GitLab, which read the token.
static int credentials(git_credential** out, const char* url, const char* user, unsigned int types, void* payload)
{
    (void)url;
    (void)user;

    const char* token = payload;

    if(!token || !*token || !(types & GIT_CREDENTIAL_USERPASS_PLAINTEXT))
        return GIT_PASSTHROUGH;

    return git_credential_userpass_plaintext_new(out, "oauth2", token);
}

tic_git* tic_git_clone(const char* url, const char* path, const char* token, bool local, tic_git_result* result)
{
    clear(result);
    start();

    if(!allowed(url, local, result))
        return NULL;

    git_clone_options options;
    git_clone_options_init(&options, GIT_CLONE_OPTIONS_VERSION);
    options.bare = 1;
    options.fetch_opts.callbacks.credentials = credentials;
    options.fetch_opts.callbacks.payload = (void*)token;

    git_repository* repo = NULL;

    if(git_clone(&repo, url, path, &options) != 0)
    {
        fail(result, "can't clone");
        return NULL;
    }

    return wrap(repo);
}

bool tic_git_remote(tic_git* git, const char* url, bool local, tic_git_result* result)
{
    clear(result);

    if(!allowed(url, local, result))
        return false;

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") == 0)
    {
        git_remote_free(remote);

        if(git_remote_set_url(git->repo, "origin", url) != 0)
            return fail(result, "can't change origin");

        return true;
    }

    if(git_remote_create(&remote, git->repo, "origin", url) != 0)
        return fail(result, "can't add origin");

    git_remote_free(remote);
    return true;
}

// The cart's files as a tree: blobs in the root and in assets/.
typedef struct
{
    git_repository* repo;
    git_treebuilder* root;
    git_treebuilder* assets;
    bool failed;
} Builder;

static void putFile(void* data, const char* path, const char* text, s32 size)
{
    Builder* builder = data;
    git_oid blob;

    if(builder->failed || git_blob_create_from_buffer(&blob, builder->repo, text, size) != 0)
    {
        builder->failed = true;
        return;
    }

    static const char Assets[] = "assets/";
    const bool asset = strncmp(path, Assets, sizeof Assets - 1) == 0;
    git_treebuilder* tree = asset ? builder->assets : builder->root;

    if(git_treebuilder_insert(NULL, tree, asset ? path + sizeof Assets - 1 : path, &blob, GIT_FILEMODE_BLOB) != 0)
        builder->failed = true;
}

static bool writeTree(git_repository* repo, const tic_cartridge* cart, const tic_script* main, git_oid* tree)
{
    Builder builder = {.repo = repo};
    bool done = false;

    if(git_treebuilder_new(&builder.root, repo, NULL) == 0 && git_treebuilder_new(&builder.assets, repo, NULL) == 0 && tic_cart_tree_save(cart, main, putFile, &builder) && !builder.failed)
    {
        git_oid assets;

        done = git_treebuilder_entrycount(builder.assets) == 0 || (git_treebuilder_write(&assets, builder.assets) == 0 && git_treebuilder_insert(NULL, builder.root, "assets", &assets, GIT_FILEMODE_TREE) == 0);

        done = done && git_treebuilder_write(tree, builder.root) == 0;
    }

    git_treebuilder_free(builder.assets);
    git_treebuilder_free(builder.root);

    return done;
}

static git_commit* headCommit(git_repository* repo)
{
    git_oid oid;
    git_commit* commit = NULL;

    if(git_reference_name_to_id(&oid, repo, Branch) == 0)
        git_commit_lookup(&commit, repo, &oid);

    return commit;
}

static bool makeCommit(git_repository* repo, const git_oid* tree, const git_commit** parents, s32 count,
                       const char* message, const char* name, const char* email, tic_git_result* result)
{
    git_signature* author = NULL;
    git_tree* object = NULL;
    git_oid commit;

    bool done = git_signature_now(&author, name, email) == 0 && git_tree_lookup(&object, repo, tree) == 0 && git_commit_create(&commit, repo, Branch, author, author, NULL, message, object, count, parents) == 0;

    git_tree_free(object);
    git_signature_free(author);

    return done || fail(result, "can't commit");
}

bool tic_git_commit(tic_git* git, const tic_cartridge* cart, const tic_script* main, const char* message,
                    const char* name, const char* email, tic_git_result* result)
{
    clear(result);

    if(!name || !*name || !email || !*email)
    {
        snprintf(result->error, sizeof result->error, "a commit needs a name and an email");
        return false;
    }

    git_oid tree;

    if(!writeTree(git->repo, cart, main, &tree))
        return fail(result, "can't store the cart");

    git_commit* head = headCommit(git->repo);

    if(head && git_oid_equal(git_commit_tree_id(head), &tree))
    {
        result->unchanged = true;
        git_commit_free(head);
        return true;
    }

    const git_commit* parents[] = {head};
    const bool done = makeCommit(git->repo, &tree, parents, head ? 1 : 0, message, name, email, result);

    git_commit_free(head);
    return done;
}

// The files of a tree, in memory, for cartree.h.
typedef struct
{
    char path[TIC_TREE_PATH];
    git_blob* blob;
} File;

typedef struct
{
    git_repository* repo;
    File files[128];
    s32 count;
} Files;

static int collect(const char* root, const git_tree_entry* entry, void* payload)
{
    Files* files = payload;

    if(git_tree_entry_type(entry) != GIT_OBJECT_BLOB || files->count == (s32)(sizeof files->files / sizeof *files->files))
        return 0;

    File* file = &files->files[files->count];
    snprintf(file->path, sizeof file->path, "%s%s", root, git_tree_entry_name(entry));

    if(git_blob_lookup(&file->blob, files->repo, git_tree_entry_id(entry)) == 0)
        files->count++;

    return 0;
}

static const char* getFile(void* data, const char* path, s32* size)
{
    Files* files = data;

    for(s32 i = 0; i < files->count; i++)
        if(strcmp(files->files[i].path, path) == 0)
        {
            *size = (s32)git_blob_rawsize(files->files[i].blob);
            return git_blob_rawcontent(files->files[i].blob);
        }

    return NULL;
}

bool tic_git_load(tic_git* git, tic_cartridge* cart, const tic_script* main, tic_git_result* result)
{
    clear(result);

    git_commit* head = headCommit(git->repo);
    git_tree* tree = NULL;

    if(!head || git_commit_tree(&tree, head) != 0)
    {
        git_commit_free(head);
        snprintf(result->error, sizeof result->error, "nothing committed yet");
        return false;
    }

    Files* files = calloc(1, sizeof *files);
    const char* paths[128];
    bool done = false;

    if(files)
        files->repo = git->repo;

    if(files && git_tree_walk(tree, GIT_TREEWALK_PRE, collect, files) == 0)
    {
        for(s32 i = 0; i < files->count; i++)
            paths[i] = files->files[i].path;

        char error[TIC_TREE_PATH];
        done = tic_cart_tree_load(cart, main, paths, files->count, getFile, files, error);

        if(!done)
            snprintf(result->error, sizeof result->error, "can't read %s", error);
    }

    for(s32 i = 0; files && i < files->count; i++)
        git_blob_free(files->files[i].blob);

    free(files);
    git_tree_free(tree);
    git_commit_free(head);

    return done;
}

bool tic_git_push(tic_git* git, const char* token, tic_git_result* result)
{
    clear(result);

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") != 0)
        return fail(result, "no origin");

    char spec[] = "refs/heads/main:refs/heads/main";
    char* specs[] = {spec};
    const git_strarray refspecs = {specs, 1};

    git_push_options options;
    git_push_options_init(&options, GIT_PUSH_OPTIONS_VERSION);
    options.callbacks.credentials = credentials;
    options.callbacks.payload = (void*)token;

    const bool done = git_remote_push(remote, &refspecs, &options) == 0;
    git_remote_free(remote);

    return done || fail(result, "can't push");
}

// The files both sides changed, after a merge that met conflicts.
static void listConflicts(git_index* index, tic_git_result* result)
{
    git_index_conflict_iterator* it = NULL;

    if(git_index_conflict_iterator_new(&it, index) != 0)
        return;

    const git_index_entry *ancestor, *ours, *theirs;

    while(git_index_conflict_next(&ancestor, &ours, &theirs, it) == 0)
    {
        const git_index_entry* entry = ours ? ours : theirs ? theirs
                                                            : ancestor;

        if(entry && result->conflicts < TIC_GIT_CONFLICTS)
            snprintf(result->conflict[result->conflicts++], TIC_TREE_PATH, "%s", entry->path);
    }

    git_index_conflict_iterator_free(it);
}

bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result)
{
    clear(result);

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") != 0)
        return fail(result, "no origin");

    char spec[] = "+refs/heads/main:refs/remotes/origin/main";
    char* specs[] = {spec};
    const git_strarray refspecs = {specs, 1};

    git_fetch_options options;
    git_fetch_options_init(&options, GIT_FETCH_OPTIONS_VERSION);
    options.callbacks.credentials = credentials;
    options.callbacks.payload = (void*)token;

    const bool fetched = git_remote_fetch(remote, &refspecs, &options, NULL) == 0;
    git_remote_free(remote);

    if(!fetched)
        return fail(result, "can't fetch");

    git_oid theirs, ours, base;

    if(git_reference_name_to_id(&theirs, git->repo, Tracking) != 0)
    {
        // nothing on origin yet
        result->unchanged = true;
        return true;
    }

    git_reference* moved = NULL;

    // nothing here yet, or nothing new here: main moves to origin's
    if(git_reference_name_to_id(&ours, git->repo, Branch) != 0 || (git_merge_base(&base, git->repo, &ours, &theirs) == 0 && git_oid_equal(&base, &ours)))
    {
        if(git_reference_name_to_id(&ours, git->repo, Branch) == 0 && git_oid_equal(&ours, &theirs))
        {
            result->unchanged = true;
            return true;
        }

        const bool done = git_reference_create(&moved, git->repo, Branch, &theirs, 1, "pull: fast-forward") == 0;
        git_reference_free(moved);
        return done || fail(result, "can't move main");
    }

    // nothing new there
    if(git_oid_equal(&base, &theirs))
    {
        result->unchanged = true;
        return true;
    }

    git_commit *local = NULL, *remoteCommit = NULL;
    git_index* index = NULL;
    bool done = false;

    if(git_commit_lookup(&local, git->repo, &ours) == 0 && git_commit_lookup(&remoteCommit, git->repo, &theirs) == 0 && git_merge_commits(&index, git->repo, local, remoteCommit, NULL) == 0)
    {
        if(git_index_has_conflicts(index))
        {
            listConflicts(index, result);
            snprintf(result->error, sizeof result->error, "%d files changed on both sides", result->conflicts);
        }
        else
        {
            git_oid tree;
            const git_commit* parents[] = {local, remoteCommit};

            done = git_index_write_tree_to(&tree, index, git->repo) == 0 && makeCommit(git->repo, &tree, parents, 2, "Merge origin/main", name, email, result);
        }
    }
    else
        fail(result, "can't merge");

    git_index_free(index);
    git_commit_free(remoteCommit);
    git_commit_free(local);

    return done;
}
