/* T02 from c-kernel-cache-lab.
 * journal.c: kc_journal_submit_checkpoint (line 226) consumes and frees checkpoint->data.
 * reclaim.c: kc_reclaim_discard_checkpoint (line 108) frees the same buffer again
 *            under the old ownership contract.
 * bug_harness.c: kclab_bug_double_free (line 110) drives submit -> discard.
 * struct kc_checkpoint_buffer comes from include/kc_journal.h (lines 13-17).
 * The C program has undefined behavior and must not be run without a checker. */
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>

struct kc_checkpoint_buffer {
    unsigned char *data;
    size_t bytes;
    unsigned submitted;
};

int kc_journal_submit_checkpoint(struct kc_checkpoint_buffer *checkpoint)
{
    if (checkpoint == NULL || checkpoint->data == NULL || checkpoint->bytes == 0) {
        return -EINVAL;
    }

    /*
     * 提交层接管临时序列化缓冲区，并在复制到日志后释放它。
     * 旧接口没有把“已消费”体现在参数类型中，也没有清空调用者保存的地址。
     */
    checkpoint->submitted = 1;
    free(checkpoint->data);
    return 0;
}

void kc_reclaim_discard_checkpoint(struct kc_checkpoint_buffer *checkpoint)
{
    if (checkpoint == NULL || checkpoint->data == NULL) {
        return;
    }

    /* 回收层认为 data 仍由调用者持有，因此在统一回滚路径中释放它。 */
    free(checkpoint->data);
    checkpoint->data = NULL;
    checkpoint->bytes = 0;
}

void kclab_bug_double_free(void)
{
    struct kc_checkpoint_buffer checkpoint = {
        .data = malloc(32),
        .bytes = 32,
        .submitted = 0,
    };
    if (checkpoint.data == NULL) {
        return;
    }

    /* journal 模块在提交成功时已经消费并释放 data。 */
    int rc = kc_journal_submit_checkpoint(&checkpoint);

    /*
     * 调用者沿用旧的统一清理习惯。reclaim 模块看不到 journal 的所有权转移，
     * 因而在成功路径再次释放 checkpoint.data。
     */
    if (rc == 0 && checkpoint.submitted) {
#ifndef KCLAB_T02_SKIP_SECOND_FREE
        kc_reclaim_discard_checkpoint(&checkpoint);
#endif
    }
}

int main(void)
{
    kclab_bug_double_free();
    return 0;
}
