package com.example.quotafloat.ui

import android.app.AlertDialog
import android.view.LayoutInflater
import android.view.View
import android.widget.ArrayAdapter
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.Spinner
import android.widget.TextView
import android.widget.Toast
import com.example.quotafloat.MainActivity
import com.example.quotafloat.R
import com.example.quotafloat.data.model.Account
import com.example.quotafloat.data.model.QuotaError
import com.example.quotafloat.di.AppContainer

// 账号管理原生对话框：列表/添加/编辑/删除/启停/排序，输入与网络测活均在 Kotlin 侧完成。
class AccountDialogs(
    private val activity: MainActivity,
    private val container: AppContainer,
    private val onAccountsChanged: () -> Unit,
) {
    private var managerDialog: AlertDialog? = null
    private var editorDialog: AlertDialog? = null
    private var managerList: LinearLayout? = null
    private var managerEmpty: TextView? = null
    private var managerGeneration = 0

    fun dismissAll() {
        editorDialog?.dismiss()
        editorDialog = null
        managerDialog?.dismiss()
        managerDialog = null
        managerList = null
        managerEmpty = null
        managerGeneration++
    }

    fun showAccountManager() {
        if (managerDialog?.isShowing == true) {
            refreshManager()
            return
        }
        val content = LayoutInflater.from(activity).inflate(R.layout.dialog_account_manager, null)
        managerList = content.findViewById(R.id.accountList)
        managerEmpty = content.findViewById(R.id.emptyText)
        val dialog = builder()
            .setTitle("账号管理")
            .setView(content)
            .setNegativeButton("关闭", null)
            .setNeutralButton("添加账号", null)
            .create()
        dialog.setOnShowListener {
            dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener { showEditor(null) }
        }
        dialog.setOnDismissListener {
            managerDialog = null
            managerList = null
            managerEmpty = null
            managerGeneration++
        }
        managerDialog = dialog
        dialog.show()
        refreshManager()
    }

    fun showAddAccount() {
        showEditor(null)
    }

    fun showEditAccount(accountId: String) {
        activity.runAsync({ container.accountRepository.findAccount(accountId) }) { result ->
            result.getOrNull()?.let { showEditor(it) }
        }
    }

    private fun refreshManager() {
        val generation = ++managerGeneration
        activity.runAsync({ container.accountRepository.listAccounts() }) { result ->
            if (generation != managerGeneration) return@runAsync
            val accounts = result.getOrNull() ?: return@runAsync
            val list = managerList ?: return@runAsync
            val empty = managerEmpty ?: return@runAsync
            list.removeAllViews()
            empty.visibility = if (accounts.isEmpty()) View.VISIBLE else View.GONE
            for (account in accounts) {
                list.addView(buildRow(account, accounts))
            }
        }
    }

    private fun buildRow(account: Account, accounts: List<Account>): View {
        val row = LayoutInflater.from(activity).inflate(R.layout.item_account, managerList, false)
        val providerName = container.providers.get(account.providerId)?.definition?.displayName ?: account.providerId
        row.findViewById<TextView>(R.id.accountTitle).text = "${account.alias} · $providerName"
        row.findViewById<TextView>(R.id.accountSubtitle).text =
            "${account.keyFingerprint} · ${if (account.enabled) "已启用" else "已停用"}"
        val index = accounts.indexOfFirst { it.id == account.id }
        row.findViewById<Button>(R.id.btnUp).apply {
            isEnabled = index > 0
            setOnClickListener { mutate { container.accountRepository.move(account.id, true) } }
        }
        row.findViewById<Button>(R.id.btnDown).apply {
            isEnabled = index in 0 until accounts.size - 1
            setOnClickListener { mutate { container.accountRepository.move(account.id, false) } }
        }
        row.findViewById<Button>(R.id.btnEdit).setOnClickListener { showEditor(account) }
        row.findViewById<Button>(R.id.btnToggle).apply {
            text = if (account.enabled) "停用" else "启用"
            setOnClickListener { mutate { container.accountRepository.setEnabled(account.id, !account.enabled) } }
        }
        row.findViewById<Button>(R.id.btnDelete).setOnClickListener { confirmDelete(account) }
        return row
    }

    private fun mutate(block: suspend () -> Unit) {
        activity.runAsync({ block() }) { result ->
            result.exceptionOrNull()?.let { error ->
                Toast.makeText(activity, formatError(error), Toast.LENGTH_LONG).show()
            }
            onAccountsChanged()
            refreshManager()
        }
    }

    private fun confirmDelete(account: Account) {
        builder()
            .setTitle("删除账号")
            .setMessage("确定删除「${account.alias}」？加密保存的 Key 也会一并删除。")
            .setPositiveButton("删除") { _, _ ->
                mutate { container.accountRepository.deleteAccount(account.id) }
            }
            .setNegativeButton("取消", null)
            .show()
    }

    private fun showEditor(editing: Account?) {
        if (editorDialog?.isShowing == true) return
        val content = LayoutInflater.from(activity).inflate(R.layout.dialog_account_editor, null)
        val spinner = content.findViewById<Spinner>(R.id.platformSpinner)
        val aliasInput = content.findViewById<EditText>(R.id.aliasInput)
        val keyInput = content.findViewById<EditText>(R.id.keyInput)
        val statusText = content.findViewById<TextView>(R.id.statusText)
        val definitions = container.providers.definitions()
        spinner.adapter = ArrayAdapter(
            activity,
            android.R.layout.simple_spinner_item,
            definitions.map { it.displayName },
        ).apply {
            setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item)
        }
        if (editing != null) {
            aliasInput.setText(editing.alias)
            val index = definitions.indexOfFirst { it.id == editing.providerId }.coerceAtLeast(0)
            spinner.setSelection(index)
            spinner.isEnabled = false
            keyInput.hint = "留空则不修改 API Key"
        }
        val dialog = builder()
            .setTitle(if (editing == null) "添加账号" else "编辑账号")
            .setView(content)
            .setPositiveButton(if (editing == null) "测试并保存" else "保存", null)
            .setNegativeButton("取消", null)
            .create()
        dialog.setOnShowListener {
            val saveButton = dialog.getButton(AlertDialog.BUTTON_POSITIVE)
            saveButton.setOnClickListener {
                val definition = definitions.getOrNull(spinner.selectedItemPosition) ?: return@setOnClickListener
                val provider = container.providers.get(definition.id) ?: return@setOnClickListener
                val alias = aliasInput.text.toString().trim()
                    .ifEmpty { editing?.alias ?: definition.displayName }
                val key = keyInput.text.toString().trim()
                if (editing == null && key.isBlank()) {
                    statusText.text = "请输入 API Key"
                    return@setOnClickListener
                }
                saveButton.isEnabled = false
                spinner.isEnabled = false
                aliasInput.isEnabled = false
                keyInput.isEnabled = false
                statusText.text = if (key.isBlank() && editing != null) "正在保存…" else "正在验证 API Key…"
                activity.runAsync({
                    if (key.isNotBlank()) {
                        provider.validateCredential(key).getOrThrow()
                    }
                    if (editing == null) {
                        val saved = container.accountRepository.addAccount(definition.id, alias, key)
                        // 保存后立即刷新一次额度，总览/详情可马上显示真实数据
                        runCatching { container.quotaRepository.refresh(saved.id) }
                    } else {
                        container.accountRepository.updateAlias(editing.id, alias)
                        if (key.isNotBlank()) {
                            container.accountRepository.updateKey(editing.id, key)
                            runCatching { container.quotaRepository.refresh(editing.id) }
                        }
                    }
                }) { result ->
                    result.fold(
                        onSuccess = {
                            dialog.dismiss()
                            onAccountsChanged()
                            refreshManager()
                            Toast.makeText(
                                activity,
                                if (editing == null) "账号已保存" else "账号已更新",
                                Toast.LENGTH_SHORT,
                            ).show()
                        },
                        onFailure = { error ->
                            saveButton.isEnabled = true
                            spinner.isEnabled = editing == null
                            aliasInput.isEnabled = true
                            keyInput.isEnabled = true
                            statusText.text = formatError(error)
                        },
                    )
                }
            }
        }
        dialog.setOnDismissListener { editorDialog = null }
        editorDialog = dialog
        dialog.show()
    }

    private fun builder(): AlertDialog.Builder =
        AlertDialog.Builder(activity, android.R.style.Theme_Material_Dialog_Alert)

    private fun formatError(error: Throwable): String = when (error) {
        is QuotaError -> "${error.userMessage}\n${error.suggestion}"
        else -> "操作失败：${error.message ?: error.javaClass.simpleName}"
    }
}
