select current_setting('server_version'), 1 + 1, null
load 'nothing'
create table t (id serial primary key, name text, n int)
insert into t (name, n) select 'name ' || i, i * 7919 % 1000 from generate_series(1, 20000) i
create index on t (n)
select count(*), sum(n), min(name), max(id) from t where n between 100 and 200
select 1 / 0
select nothing from t
create function fact(n int) returns numeric language plpgsql as $$ declare r numeric := 1; begin for i in 1..n loop r := r * i; end loop; raise notice 'did %', n; return r; end $$
select fact(25)
do $$ begin perform 1 / 0; exception when division_by_zero then raise notice 'caught: %', sqlerrm; end $$
select to_tsvector('english', 'The quick foxes were jumping over lazy dogs')
begin
delete from t
rollback
select count(*) from t
select md5(string_agg(name, ',' order by id)) from t
select '{"a": [1, {"b": 2}]}'::jsonb #> '{a,1,b}'
select regexp_replace('foo bar', '(\w+) (\w+)', '\2 \1')
vacuum analyze t
