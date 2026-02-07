# SQL Injection and Parameter Binding Fixes

## ADDED Requirements

#### Requirement: SQL_PARAMETER_BINDING
所有数据库查询必须使用参数化查询，禁止字符串拼接构造 SQL 语句。

**Scenario: 消息保存参数绑定**
GIVEN `ChatMessageService::saveMessageToDatabase()` 被调用
WHEN 执行 SQL INSERT 语句时
THEN 必须使用参数绑定传递 message 字段数据
AND 禁止将用户输入直接拼接到 SQL 字符串中

**Scenario: 群组创建参数绑定**
GIVEN `GroupChatService::createGroup()` 被调用  
WHEN 执行 INSERT INTO chat_groups 时
THEN groupId、groupName、description、ownerId 必须通过参数绑定传递
AND 禁止使用字符串拼接如 `"VALUES ('" + groupId + "', ...)`

#### Requirement: SQL_INJECTION_PREVENTION
所有用户输入在用于 SQL 查询前必须经过验证和转义，或通过参数化查询处理。

**Scenario: 群组搜索防注入**
GIVEN 用户提交搜索关键词
WHEN `GroupChatService::searchGroups()` 构建 SQL 查询时
THEN 关键词必须通过参数绑定传递
AND 禁止直接拼接到 WHERE 子句

**Scenario: 动态 IN 子句安全处理**
GIVEN 需要构建包含多个 groupId 的 IN 子句
WHEN 构建 SQL 时
THEN 必须使用参数占位符如 `IN ($1, $2, $3)`
AND 禁止字符串拼接如 `IN ('" + id1 + "', '" + id2 + "')`

## MODIFIED Requirements

#### Requirement: DATABASE_SERVICE_API
`DatabaseService::executeQuery()` 和 `executeUpdate()` 必须支持参数化查询。

**Scenario: 参数化查询执行**
GIVEN SQL 语句包含 `$N` 占位符
WHEN 调用 executeQuery/executeUpdate 时
THEN 必须提供对应数量的参数值
AND 数据库驱动负责正确转义和绑定

## REMOVED Requirements

#### Requirement: STRING_CONCAT_SQL
禁止使用字符串拼接构造 SQL 查询语句。

**Scenario: 移除危险代码**
GIVEN 代码中存在字符串拼接构造 SQL
WHEN 进行安全审计时
THEN 所有此类代码必须重构为参数化查询
AND 删除危险的字符串拼接模式
